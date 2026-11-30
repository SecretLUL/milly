# Automatische Tests für den Spielkern. Laufen ohne Grafik und Sound.
add_executable(milly_tests
  haupt.cpp
  test_inspektion.cpp
  test_attachments.cpp
  test_ausruestung_neu.cpp
  test_auszeichnungen.cpp
  test_bewegung.cpp
  test_bildraten.cpp
  test_bildvergleich.cpp
  test_boss_vex.cpp
  test_bosse_phase1.cpp
  test_diagnose.cpp
  test_eingabe.cpp
  test_einschlag.cpp
  test_explosion.cpp
  test_feld_ks_basis.cpp
  test_feld_neu.cpp
  test_figuren.cpp
  test_fortschritt.cpp
  test_gedraenge.cpp
  test_gegner.cpp
  test_killserien_nutzen.cpp
  test_konto.cpp
  test_profil.cpp
  test_koop.cpp
  test_koop_erweitert.cpp
  test_ks_geschuetz.cpp
  test_ks_juggernaut.cpp
  test_ks_luftschlag.cpp
  test_navigation.cpp
  test_neue_gegner.cpp
  test_trophaeen_hardcore.cpp
  test_sniper.cpp
  test_wellen.cpp
  test_wellen_events.cpp
  test_takt.cpp
  test_umfallen.cpp
  test_update.cpp
  test_waffe.cpp
  test_waffen.cpp
  test_waffen_geometrie.cpp
  test_werkbank_praxis.cpp
  test_welt.cpp
  test_werte.cpp)
target_link_libraries(milly_tests PRIVATE milly_kern milly_waffenmodell)
target_include_directories(milly_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(milly_tests SYSTEM PRIVATE "${doctest_SOURCE_DIR}")
# Vorkompilierte Kopfdateien (Refactoring Phase 3): doctest und stabile Standard-Header werden einmal statt
# 42-mal übersetzt. Projekt-Header bleiben bewusst draußen, damit Änderungen an spiel.h/werte.h nicht alle
# 42 Test-Dateien neu anstoßen. Mit -DMILLY_PCH=OFF lässt sich prüfen, dass jede Datei alle Includes hat.
if(MILLY_PCH)
  target_precompile_headers(milly_tests PRIVATE
    <doctest/doctest.h>
    <algorithm> <array> <cmath> <cstdint> <filesystem> <fstream> <memory> <string> <vector>)
  # haupt.cpp setzt DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN vor dem ersten doctest-Include.
  set_source_files_properties(haupt.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()
# Die Tests rechnen mit den echten Werte-Dateien des Projekts.
target_compile_definitions(milly_tests PRIVATE MILLY_QUELLORDNER="${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(milly_tests PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(milly_tests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME milly_tests COMMAND milly_tests)
