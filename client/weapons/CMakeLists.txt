# Pure C++20 library for all 18 3D weapon models (17 workbench weapons + Minigun) and the 3D geometry checker.
# Intentionally free of raylib/OpenGL/Windows so milly_tests (Windows & Linux) can verify all weapon models mathematically.
add_library(milly_weapon_models STATIC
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
  scar_h.cpp
  browning_725.cpp
  kar98k.cpp
  mk14_ebr.cpp
  fn_fal.cpp
  barrett_m82.cpp
  pkp_pecheneg.cpp
  mg4.cpp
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
