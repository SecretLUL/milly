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
endif()

# Das ganze Spiel als Bibliothek; daraus entstehen zwei Programme (M5d, Schritt 17.4):
#   milly.exe  (bin\)    mit Konsole: Tests, Werkzeuge, Prüfungen. Name, Ort und Verhalten bleiben, wie sie waren.
#   Milly.exe  (start\)  ohne Konsole, mit Symbol: die Startdatei des Spielers. werkzeuge\bauen.bat kopiert sie in den Projektordner.
add_library(milly_spiel STATIC
  anzeige.cpp
  auswertung_menue.cpp
  diagnose_win.cpp
  effekte.cpp
  effekte_bosse.cpp
  effekte_ereignisse.cpp
  effekte_explosion.cpp
  effekte_treffer.cpp
  effekte_vex.cpp
  einstellungen.cpp
  einstellungen_menue.cpp
  fortschritt_menue.cpp
  gl_extra.cpp
  haupt.cpp
  haupt_abschluss.cpp
  haupt_bild.cpp
  haupt_eingabe.cpp
  haupt_koop.cpp
  haupt_menues.cpp
  haupt_takt.cpp
  haupt_testbilder.cpp
  haupt_ton.cpp
  haupt_wechsel.cpp
  haupt_werkzeuge.cpp
  hauptmenue.cpp
  hud_ausruestung.cpp
  hud_events.cpp
  hud_ping.cpp
  industrie_welt.cpp
  konsole_win.cpp
  konto_client.cpp
  konto_menue.cpp
  koop_client.cpp
  koop_menue.cpp
  ladebild.cpp
  meldung_win.cpp
  menue.cpp
  menue_szene.cpp
  optionen.cpp
  prozess_win.cpp
  rohmaus_win.cpp
  start_menue.cpp
  profil_grafik.cpp
  profil_menue.cpp
  schrift.cpp
  stil.cpp
  symbole.cpp
  szenenbild_spieler.cpp
  szene_ausruestung.cpp
  szene_bosse.cpp
  szene_events.cpp
  szene_feld_ks.cpp
  szene_feld_neu.cpp
  szene_koop.cpp
  szene_ks_geschuetz.cpp
  szene_ks_juggernaut.cpp
  szene_ks_luftschlag.cpp
  szene_vex.cpp
  szenenbild.cpp
  szenenbild_figuren.cpp
  szenenbild_waffe.cpp
  szenenbild_werkbank.cpp
  tasten.cpp
  text.cpp
  ton.cpp
  ton_ausruestung.cpp
  ton_events.cpp
  ton_koop_ping.cpp
  update_start.cpp
  werkbank_loadout.cpp
  werkbank_menue.cpp
  werkbank_skins.cpp
  werkbank_umbau.cpp
  werkbank_wechsler.cpp
  werkbank_werte.cpp
  zeichner.cpp)
target_link_libraries(milly_spiel PUBLIC milly_kern milly_waffenmodell milly_imgui raylib dbghelp winhttp)
target_include_directories(milly_spiel SYSTEM PRIVATE
  "${miniaudio_SOURCE_DIR}"
  "${nanosvg_SOURCE_DIR}/src"
  "${raylib_SOURCE_DIR}/src")
if(MSVC)
  target_compile_options(milly_spiel PRIVATE /W3 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
  target_compile_definitions(milly_spiel PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()

add_executable(milly start_konsole.cpp)
target_link_libraries(milly PRIVATE milly_spiel)

# Zielname und Ordner sind andere als bei milly.exe: Windows unterscheidet Groß- und Kleinschreibung nicht.
add_executable(milly_start WIN32 start_fenster.cpp milly.rc)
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
