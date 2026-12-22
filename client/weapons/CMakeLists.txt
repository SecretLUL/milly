# Pure C++20 library for all 3D weapon models (core/weapons.def + Minigun) and the 3D geometry checker.
# Intentionally free of raylib/OpenGL/Windows so milly_tests (Windows & Linux) can verify all weapon models mathematically.
# One <id>.cpp per row of the central weapon table.
set(WEAPON_TABLE "${CMAKE_SOURCE_DIR}/core/weapons.def")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WEAPON_TABLE}")
file(STRINGS "${WEAPON_TABLE}" WEAPON_ROWS REGEX "^MILLY_WEAPON\\(")
set(WEAPON_SOURCES)
foreach(row IN LISTS WEAPON_ROWS)
  string(REGEX REPLACE "^[^\"]*\"([a-z0-9_]+)\".*$" "\\1.cpp" source "${row}")
  list(APPEND WEAPON_SOURCES "${source}")
endforeach()

add_library(milly_weapon_models STATIC
  ../weapon_model.cpp
  ../weapons_checker.cpp
  common.cpp
  ${WEAPON_SOURCES}
  # Special weapon "minigun" (Juggernaut suit & Juggernaut enemy)
  minigun.cpp)
target_link_libraries(milly_weapon_models PUBLIC milly_core)
target_include_directories(milly_weapon_models PUBLIC "${CMAKE_SOURCE_DIR}")
if(MSVC)
  target_compile_options(milly_weapon_models PRIVATE /W3 /permissive- /utf-8)
  target_compile_definitions(milly_weapon_models PRIVATE NOMINMAX)
else()
  target_compile_options(milly_weapon_models PRIVATE -Wall -Wextra)
endif()
