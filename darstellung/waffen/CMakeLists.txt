# Reine C++20-Bibliothek für alle 16 3D-Waffenmodelle und den 3D-Geometrie-Prüfer.
# Bewusst ohne raylib/OpenGL/Windows, damit auch milly_tests (Windows & Linux)
# alle Waffenmodelle mathematisch prüfen können.
add_library(milly_waffenmodell STATIC
  ../waffenmodell.cpp
  ../waffen_pruefer.cpp
  gemeinsam.cpp
  sturmgewehr.cpp
  mp.cpp
  schrotflinte.cpp
  pistole.cpp
  scharfschuetze.cpp
  lmg.cpp
  granatwerfer.cpp
  dmr.cpp
  sturmgewehr_leise.cpp
  deagle.cpp
  revolver.cpp
  aa12.cpp
  p90.cpp
  vector.cpp
  armbrust.cpp
  rpg.cpp
  flammenwerfer.cpp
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
