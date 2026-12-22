# Automated unit tests for the game core and weapon models (headless, no graphics or audio).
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
  test_vex_coop.cpp
  test_bosses_phase1.cpp
  test_diagnostics.cpp
  test_input.cpp
  test_impact.cpp
  test_explosion.cpp
  test_field_ks_base.cpp
  test_field_new.cpp
  test_overdrive_base.cpp
  test_overdrive_m2.cpp
  test_overdrive_m3.cpp
  test_overdrive_m4.cpp
  test_overdrive_m5.cpp
  test_overdrive_m6.cpp
  test_overdrive_m7.cpp
  test_overdrive_audit.cpp
  test_figures.cpp
  test_progress.cpp
  test_crowding.cpp
  test_enemies.cpp
  test_killstreaks_use.cpp
  test_account.cpp
  test_profile.cpp
  test_coop.cpp
  test_coop_extended.cpp
  test_pings_killfeed.cpp
  test_pvp.cpp
  test_ks_turret.cpp
  test_ks_juggernaut.cpp
  test_ks_airstrike.cpp
  test_k9.cpp
  test_navigation.cpp
  test_new_enemies.cpp
  test_trophies_hardcore.cpp
  test_sniper.cpp
  test_waves.cpp
  test_waves_events.cpp
  test_tick.cpp
  test_fall_over.cpp
  test_update.cpp
  test_text.cpp
  test_icons.cpp
  test_fortress_economy.cpp
  test_fortress_sectors.cpp
  test_fortress_defense.cpp
  test_fortress_siege.cpp
  test_net_mtu.cpp
  ../client/text.cpp
  ../client/coop_client.cpp
  test_weapon.cpp
  test_weapons.cpp
  test_weapons_geometry.cpp
  test_workbench_practice.cpp
  test_world.cpp
  test_values.cpp)
target_link_libraries(milly_tests PRIVATE milly_core milly_weapon_models)
target_include_directories(milly_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(milly_tests SYSTEM PRIVATE "${doctest_SOURCE_DIR}")
# Precompiled headers: doctest and stable standard headers are compiled once instead of per test file.
# Project headers stay excluded so edits to game.h/values.h do not rebuild all test files.
# Pass -DMILLY_PCH=OFF to verify every test file includes its own headers.
if(MILLY_PCH)
  target_precompile_headers(milly_tests PRIVATE
    <doctest/doctest.h>
    <algorithm> <array> <cmath> <cstdint> <filesystem> <fstream> <memory> <string> <vector>)
  # main.cpp defines DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN before the first doctest include.
  set_source_files_properties(main.cpp ../client/text.cpp ../client/coop_client.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()
# Tests read the project's live config/*.toml files.
target_compile_definitions(milly_tests PRIVATE MILLY_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(milly_tests PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(milly_tests PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME milly_tests COMMAND milly_tests)
