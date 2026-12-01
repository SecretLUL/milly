# Darstellung: Fenster, Grafik, Sound, Steuerung. Zeigt an, was der Kern sagt.

# Dear ImGui und rlImGui bringen kein eigenes Build-Skript mit; wir bauen sie als kleine Bibliothek.
add_library(milly_imgui STATIC
  "${imgui_SOURCE_DIR}/imgui.cpp"
  "${imgui_SOURCE_DIR}/imgui_draw.cpp"
  "${imgui_SOURCE_DIR}/imgui_tables.cpp"
  "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
  "${rlimgui_SOURCE_DIR}/rlImGui.cpp")
target_include_directories(milly_imgui SYSTEM PUBLIC "${imgui_SOURCE_DIR}" "${rlimgui_SOURCE_DIR}")
target_link_libraries(milly_imgui PUBLIC raylib)
if(MSVC)
  target_compile_options(milly_imgui PRIVATE /W0 /utf-8)
  target_compile_definitions(milly_imgui PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(milly_imgui PRIVATE -w)
endif()

# Das ganze Spiel als Bibliothek; daraus entstehen zwei Programme (M5d, Schritt 17.4):
#   milly.exe  (bin\)    mit Konsole: Tests, Werkzeuge, Prüfungen. Name, Ort und Verhalten bleiben, wie sie waren.
#   Milly.exe  (start\)  ohne Konsole, mit Symbol: die Startdatei des Spielers. tools\build.bat kopiert sie in den Projektordner.
add_library(milly_spiel STATIC
  hud.cpp
  hud_combat.cpp
  hud_status.cpp
  hud_coop.cpp
  results_menu.cpp
  effects.cpp
  effects_bosses.cpp
  effects_events.cpp
  effects_explosion.cpp
  effects_hits.cpp
  effects_vex.cpp
  settings.cpp
  settings_menu.cpp
  progress_menu.cpp
  gl_extra.cpp
  main.cpp
  main_shutdown.cpp
  main_frame.cpp
  main_input.cpp
  main_coop.cpp
  main_menus.cpp
  main_tick.cpp
  main_test_images.cpp
  main_audio.cpp
  main_switch.cpp
  main_tools.cpp
  main_menu.cpp
  hud_equipment.cpp
  hud_events.cpp
  hud_bosses.cpp
  hud_ping.cpp
  industrial_world.cpp
  account_client.cpp
  account_menu.cpp
  coop_client.cpp
  coop_menu.cpp
  loading_screen.cpp
  menu.cpp
  menu_scene.cpp
  options.cpp
  start_menu.cpp
  profile_graphics.cpp
  profile_menu.cpp
  font.cpp
  style.cpp
  icons.cpp
  scene_frame_player.cpp
  scene_equipment.cpp
  scene_bosses.cpp
  scene_events.cpp
  scene_field_ks.cpp
  scene_field_new.cpp
  scene_coop.cpp
  scene_ks_turret.cpp
  scene_ks_juggernaut.cpp
  scene_ks_airstrike.cpp
  scene_vex.cpp
  scene_frame.cpp
  scene_frame_figures.cpp
  scene_frame_weapon.cpp
  scene_frame_workbench.cpp
  keys.cpp
  text.cpp
  audio.cpp
  audio_synth.cpp
  audio_equipment.cpp
  audio_events.cpp
  audio_coop_ping.cpp
  update_start.cpp
  workbench_loadout.cpp
  workbench_menu.cpp
  workbench_skins.cpp
  workbench_modify.cpp
  workbench_switcher.cpp
  workbench_values.cpp
  renderer.cpp
  renderer_meshes.cpp)

if(WIN32)
  target_sources(milly_spiel PRIVATE
    console_win.cpp
    diagnostics_win.cpp
    message_win.cpp
    process_win.cpp
    raw_mouse_win.cpp)
  target_link_libraries(milly_spiel PUBLIC milly_kern milly_waffenmodell milly_imgui raylib dbghelp winhttp)
else()
  target_sources(milly_spiel PRIVATE
    console_posix.cpp
    diagnostics_posix.cpp
    message_posix.cpp
    process_posix.cpp
    raw_mouse_posix.cpp)
  target_link_libraries(milly_spiel PUBLIC milly_kern milly_waffenmodell milly_imgui raylib dl pthread)
  find_package(CURL QUIET)
  if(CURL_FOUND)
    target_link_libraries(milly_spiel PRIVATE CURL::libcurl)
    target_compile_definitions(milly_spiel PRIVATE MILLY_MIT_LIBCURL=1)
  endif()
endif()

target_include_directories(milly_spiel SYSTEM PRIVATE
  "${miniaudio_SOURCE_DIR}"
  "${nanosvg_SOURCE_DIR}/src"
  "${raylib_SOURCE_DIR}/src")
if(MSVC)
  target_compile_options(milly_spiel PRIVATE /W3 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
  target_compile_definitions(milly_spiel PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  target_compile_options(milly_spiel PRIVATE -Wall -Wextra)
endif()

add_executable(milly start_console.cpp)
target_link_libraries(milly PRIVATE milly_spiel)

if(WIN32)
  # Zielname und Ordner sind andere als bei milly.exe: Windows unterscheidet Groß- und Kleinschreibung nicht.
  add_executable(milly_start WIN32 start_window.cpp milly.rc)
  target_link_libraries(milly_start PRIVATE milly_spiel)
  set_target_properties(milly_start PROPERTIES
    OUTPUT_NAME "Milly"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/start")
  if(MSVC)
    target_compile_options(milly PRIVATE /W3 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
    target_compile_options(milly_start PRIVATE /W3 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
    target_compile_definitions(milly_start PRIVATE NOMINMAX)
    target_link_options(milly PRIVATE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
    target_link_options(milly_start PRIVATE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
  endif()
else()
  target_compile_options(milly PRIVATE -Wall -Wextra)
  target_link_options(milly PRIVATE -rdynamic)
endif()
