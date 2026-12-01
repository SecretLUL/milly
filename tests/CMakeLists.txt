# Automatische Tests für den Spielkern. Laufen ohne Grafik und Sound.
add_executable(milly_tests
  main.cpp
  test_inspect.cpp
  test_attachments.cpp
  test_equipment_new.cpp
  test_medals.cpp
  test_movement.cpp
  test_frame_rates.cpp
  test_image_compare.cpp
  test_boss_vex.cpp
  test_bosses_phase1.cpp
  test_diagnostics.cpp
  test_input.cpp
  test_impact.cpp
  test_explosion.cpp
  test_field_ks_base.cpp
  test_field_new.cpp
  test_figures.cpp
  test_progress.cpp
  test_crowding.cpp
  test_enemies.cpp
  test_killstreaks_use.cpp
  test_account.cpp
  test_profile.cpp
  test_coop.cpp
  test_coop_extended.cpp
  test_ks_turret.cpp
  test_ks_juggernaut.cpp
  test_ks_airstrike.cpp
  test_navigation.cpp
  test_new_enemies.cpp
  test_trophies_hardcore.cpp
  test_sniper.cpp
  test_waves.cpp
  test_waves_events.cpp
  test_tick.cpp
  test_fall_over.cpp
  test_update.cpp
  test_weapon.cpp
  test_weapons.cpp
  test_weapons_geometry.cpp
  test_workbench_practice.cpp
  test_world.cpp
  test_values.cpp)
target_link_libraries(milly_tests PRIVATE milly_kern milly_waffenmodell)
target_include_directories(milly_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(milly_tests SYSTEM PRIVATE "${doctest_SOURCE_DIR}")
# Vorkompilierte Kopfdateien (Refactoring Phase 3): doctest und stabile Standard-Header werden einmal statt
# 42-mal übersetzt. Projekt-Header bleiben bewusst draußen, damit Änderungen an game.h/values.h nicht alle
# 42 Test-Dateien neu anstoßen. Mit -DMILLY_PCH=OFF lässt sich prüfen, dass jede Datei alle Includes hat.
if(MILLY_PCH)
  target_precompile_headers(milly_tests PRIVATE
    <doctest/doctest.h>
    <algorithm> <array> <cmath> <cstdint> <filesystem> <fstream> <memory> <string> <vector>)
  # main.cpp setzt DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN vor dem ersten doctest-Include.
  set_source_files_properties(main.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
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
