# Reine C++20-Bibliothek für alle 18 3D-Waffenmodelle (17 Werkbank-Waffen + Minigun) und den 3D-Geometrie-Prüfer.
# Bewusst ohne raylib/OpenGL/Windows, damit auch milly_tests (Windows & Linux)
# alle Waffenmodelle mathematisch prüfen können.
add_library(milly_waffenmodell STATIC
  ../weapon_model.cpp
  ../weapons_checker.cpp
  common.cpp
  assault_rifle.cpp
  smg.cpp
  shotgun.cpp
  pistol.cpp
  sniper_rifle.cpp
  lmg.cpp
  grenade_launcher.cpp
  dmr.cpp
  assault_rifle_silenced.cpp
  deagle.cpp
  revolver.cpp
  aa12.cpp
  p90.cpp
  vector.cpp
  crossbow.cpp
  rpg.cpp
  flamethrower.cpp
  # Grundgerüst 29.11.2026: Sonderwaffe „minigun“ (Juggernaut-Anzug & -Gegner, Gruppe „juggernaut“)
  minigun.cpp)
target_link_libraries(milly_waffenmodell PUBLIC milly_kern)
target_include_directories(milly_waffenmodell PUBLIC "${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(milly_waffenmodell PRIVATE /W3 /permissive- /utf-8)
  target_compile_definitions(milly_waffenmodell PRIVATE NOMINMAX)
else()
  target_compile_options(milly_waffenmodell PRIVATE -Wall -Wextra)
endif()
