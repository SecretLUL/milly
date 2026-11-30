# milly_server: der Spielkern ohne Grafik, für den Lasttest auf dem NAS (M3) und
# später als Server für den Koop (M6). Läuft unter Windows und Linux.
add_executable(milly_server haupt.cpp)
target_link_libraries(milly_server PRIVATE milly_kern)
if(MSVC)
  target_compile_options(milly_server PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(milly_server PRIVATE -Wall -Wextra)
  # Die C++-Laufzeit fest einbauen: So läuft das Programm auf dem NAS, ohne dass
  # dort passende Bibliotheken installiert sein müssen.
  target_link_options(milly_server PRIVATE -static-libstdc++ -static-libgcc)
endif()
