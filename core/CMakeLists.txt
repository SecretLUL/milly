# Game core: depends on NO graphics, audio, or windowing library.
# Only headless libraries are allowed: Jolt Physics (collision), toml++ (config files), and Recast/Detour (enemy navigation).

# Recast/Detour: only the three components needed by the game (navmesh build, pathfinding, crowd avoidance), without demos or tests.
set(RECAST_DIR "${recastnavigation_SOURCE_DIR}")
file(GLOB RECAST_SOURCES
  "${RECAST_DIR}/Recast/Source/*.cpp"
  "${RECAST_DIR}/Detour/Source/*.cpp"
  "${RECAST_DIR}/DetourCrowd/Source/*.cpp")
add_library(milly_recast STATIC ${RECAST_SOURCES})
target_include_directories(milly_recast SYSTEM PUBLIC
  "${RECAST_DIR}/Recast/Include"
  "${RECAST_DIR}/Detour/Include"
  "${RECAST_DIR}/DetourCrowd/Include")
if(MSVC)
  target_compile_options(milly_recast PRIVATE /W0)
else()
  target_compile_options(milly_recast PRIVATE -w)
endif()

# ENet: reliable and unreliable UDP networking for co-op.
set(ENET_DIR "${enet_SOURCE_DIR}")
set(ENET_SOURCES
  "${ENET_DIR}/callbacks.c"
  "${ENET_DIR}/compress.c"
  "${ENET_DIR}/host.c"
  "${ENET_DIR}/list.c"
  "${ENET_DIR}/packet.c"
  "${ENET_DIR}/peer.c"
  "${ENET_DIR}/protocol.c")
if(WIN32)
  list(APPEND ENET_SOURCES "${ENET_DIR}/win32.c")
else()
  list(APPEND ENET_SOURCES "${ENET_DIR}/unix.c")
endif()
add_library(milly_enet STATIC ${ENET_SOURCES})
target_include_directories(milly_enet SYSTEM PUBLIC "${ENET_DIR}/include")
if(WIN32)
  target_link_libraries(milly_enet PUBLIC ws2_32 winmm)
  target_compile_definitions(milly_enet PRIVATE _WINSOCK_DEPRECATED_NO_WARNINGS)
else()
  target_compile_definitions(milly_enet PRIVATE
    HAS_FCNTL=1 HAS_POLL=1 HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1
    HAS_GETHOSTBYADDR_R=1 HAS_GETHOSTBYNAME_R=1 HAS_INET_PTON=1 HAS_INET_NTOP=1
    HAS_MSGHDR_FLAGS=1 HAS_SOCKLEN_T=1)
endif()
if(MSVC)
  target_compile_options(milly_enet PRIVATE /W0)
else()
  target_compile_options(milly_enet PRIVATE -w)
endif()

add_library(milly_core STATIC
  build.cpp
  frame_rates.cpp
  image_compare.cpp
  bot.cpp
  file.cpp
  diagnostics_memory.cpp
  input.cpp
  figures.cpp
  progress.cpp
  progress_profile.cpp
  progress_trophies.cpp
  map.cpp
  map_industrial.cpp
  map_killhouse.cpp
  account.cpp
  account_api.cpp
  coop_server.cpp
  navigation.cpp
  net_packets.cpp
  net_transport.cpp
  physics.cpp
  sha256.cpp
  signature.cpp
  game.cpp
  game_weapons.cpp
  game_combat.cpp
  game_equipment.cpp
  game_bosses.cpp
  game_events.cpp
  game_field.cpp
  game_field_new.cpp
  game_enemies.cpp
  game_enemies_specialists.cpp
  game_coop.cpp
  game_pvp.cpp
  game_ks_turret.cpp
  game_ks_juggernaut.cpp
  game_ks_airstrike.cpp
  game_ks_k9.cpp
  game_ping.cpp
  game_vex.cpp
  game_overdrive.cpp
  game_upgrades.cpp
  game_mystery.cpp
  game_duels.cpp
  game_fortress.cpp
  game_fortress_defense.cpp
  game_waves.cpp
  game_state.cpp
  update.cpp
  world.cpp
  values.cpp
  values_enemies.cpp
  values_catalog.cpp)
target_include_directories(milly_core PUBLIC "${CMAKE_SOURCE_DIR}")
target_include_directories(milly_core SYSTEM PRIVATE "${tomlplusplus_SOURCE_DIR}/include")
# Threads: co-op server status queries run on a dedicated worker thread.
find_package(Threads REQUIRED)
target_link_libraries(milly_core PRIVATE Jolt milly_recast PUBLIC milly_enet Threads::Threads)
if(WIN32)
  # Self-updater signature verification: uses built-in Windows BCrypt, no extra library.
  target_link_libraries(milly_core PUBLIC bcrypt)
endif()
if(MSVC)
  target_compile_options(milly_core PRIVATE /W4 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
else()
  target_compile_options(milly_core PRIVATE -Wall -Wextra)
endif()
