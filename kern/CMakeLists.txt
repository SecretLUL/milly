# Spielkern: hängt von KEINER Grafik-, Sound- oder Fenster-Bibliothek ab.
# Erlaubt sind nur Bibliotheken ohne Grafik: Jolt Physics (Kollisionen),
# toml++ (Werte-Dateien lesen) und Recast/Detour (Laufwege der Gegner).

# Recast/Detour: nur die drei Teile, die das Spiel braucht (Lauffläche
# berechnen, Wege suchen, Ausweichen). Ohne Beispielprogramm und Tests.
set(RECAST_ORDNER "${recastnavigation_SOURCE_DIR}")
file(GLOB RECAST_QUELLEN
  "${RECAST_ORDNER}/Recast/Source/*.cpp"
  "${RECAST_ORDNER}/Detour/Source/*.cpp"
  "${RECAST_ORDNER}/DetourCrowd/Source/*.cpp")
add_library(milly_recast STATIC ${RECAST_QUELLEN})
target_include_directories(milly_recast SYSTEM PUBLIC
  "${RECAST_ORDNER}/Recast/Include"
  "${RECAST_ORDNER}/Detour/Include"
  "${RECAST_ORDNER}/DetourCrowd/Include")
if(MSVC)
  target_compile_options(milly_recast PRIVATE /W0)
else()
  target_compile_options(milly_recast PRIVATE -w)
endif()

# ENet (Koop-Einschub / M6): zuverlässige und unzuverlässige UDP-Verbindungen.
set(ENET_ORDNER "${enet_SOURCE_DIR}")
set(ENET_QUELLEN
  "${ENET_ORDNER}/callbacks.c"
  "${ENET_ORDNER}/compress.c"
  "${ENET_ORDNER}/host.c"
  "${ENET_ORDNER}/list.c"
  "${ENET_ORDNER}/packet.c"
  "${ENET_ORDNER}/peer.c"
  "${ENET_ORDNER}/protocol.c")
if(WIN32)
  list(APPEND ENET_QUELLEN "${ENET_ORDNER}/win32.c")
else()
  list(APPEND ENET_QUELLEN "${ENET_ORDNER}/unix.c")
endif()
add_library(milly_enet STATIC ${ENET_QUELLEN})
target_include_directories(milly_enet SYSTEM PUBLIC "${ENET_ORDNER}/include")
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

add_library(milly_kern STATIC
  bau.cpp
  bildraten.cpp
  bildvergleich.cpp
  bot.cpp
  datei.cpp
  diagnose_speicher.cpp
  eingabe.cpp
  figuren.cpp
  fortschritt.cpp
  fortschritt_profil.cpp
  fortschritt_trophaeen.cpp
  karte.cpp
  karte_industrie.cpp
  konto.cpp
  konto_api.cpp
  koop_server.cpp
  navigation.cpp
  netz.cpp
  physik.cpp
  sha256.cpp
  signatur.cpp
  spiel.cpp
  spiel_ausruestung.cpp
  spiel_bosse.cpp
  spiel_events.cpp
  spiel_feld.cpp
  spiel_feld_neu.cpp
  spiel_gegner.cpp
  spiel_koop.cpp
  spiel_ks_geschuetz.cpp
  spiel_ks_juggernaut.cpp
  spiel_ks_luftschlag.cpp
  spiel_ping.cpp
  spiel_vex.cpp
  spiel_wellen.cpp
  spielzustand.cpp
  update.cpp
  welt.cpp
  werte.cpp)
target_include_directories(milly_kern PUBLIC "${CMAKE_SOURCE_DIR}")
target_include_directories(milly_kern SYSTEM PRIVATE "${tomlplusplus_SOURCE_DIR}/include")
# Threads: Die Status-Abfrage eines Koop-Servers läuft in einem eigenen Thread (M5d).
find_package(Threads REQUIRED)
target_link_libraries(milly_kern PRIVATE Jolt milly_recast PUBLIC milly_enet Threads::Threads)
if(WIN32)
  # Signatur des Selbst-Updaters (M5d, Schritt 17): Bordmittel von Windows, keine neue Bibliothek.
  target_link_libraries(milly_kern PUBLIC bcrypt)
endif()
if(MSVC)
  target_compile_options(milly_kern PRIVATE /W4 /permissive- /utf-8 $<$<CONFIG:Release>:/Zi> $<$<CONFIG:Release>:/FS>)
else()
  target_compile_options(milly_kern PRIVATE -Wall -Wextra)
endif()
