# milly_server: headless game core server for stress tests and co-op multiplayer (Windows & Linux).
add_executable(milly_server main.cpp)
target_link_libraries(milly_server PRIVATE milly_core)
if(MSVC)
  target_compile_options(milly_server PRIVATE /W4 /permissive- /utf-8)
else()
  target_compile_options(milly_server PRIVATE -Wall -Wextra)
  # Statically link the C++ runtime so the server runs on NAS/minimal Linux hosts without matching system libraries.
  target_link_options(milly_server PRIVATE -static-libstdc++ -static-libgcc)
endif()
