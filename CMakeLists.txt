cmake_minimum_required(VERSION 3.24)
project(milly LANGUAGES C CXX)

# ---------------------------------------------------------------------------
# Milly project layout:
#   core/    Deterministic 60 Hz game core without graphics, audio, or windowing.
#   client/  Windowing, 3D rendering, audio, HUD, menus, and input.
#   server/  Headless server (milly_server) for co-op & stress tests.
#   tests/   Automated doctest suite for game core & weapon models.
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(MILLY_CORE_ONLY "Build only game core and tests (without graphics and audio)" OFF)
option(MILLY_ASAN "Build with AddressSanitizer" OFF)
option(MILLY_PCH "Use precompiled headers for tests (faster builds)" ON)

if(MSVC)
  # Windows defaults to a 1 MB stack (Linux: 8 MB). With JoltPhysics, OpenGL drivers,
  # and AddressSanitizer redzones, 4 MB provides a safe margin.
  add_link_options(/STACK:4194304)
endif()

if(MILLY_ASAN)
  if(MSVC)
    # /RTC1 (default in Debug builds) is incompatible with AddressSanitizer.
    foreach(var CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG)
      string(REPLACE "/RTC1" "" ${var} "${${var}}")
    endforeach()
    add_compile_options(/fsanitize=address)
  else()
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
  endif()
endif()

include(FetchContent)

# Pinned dependency revisions (checked via `git ls-remote`).
# Header-only or manually built libraries are only fetched (SOURCE_SUBDIR points to a non-existent dir).
FetchContent_Declare(doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG        2d0a9359a60c51affe2a9bebb1be1dca47868151 # v2.5.3
  SOURCE_SUBDIR  do-not-build)
FetchContent_Declare(tomlplusplus
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG        30172438cee64926dc41fdd9c11fb3ba5b2ba9de # v3.4.0
  SOURCE_SUBDIR  do-not-build)
# Recast/Detour: enemy navigation meshes. No releases since 2023, pinned to 2026-02-27 commit (Zlib license).
FetchContent_Declare(recastnavigation
  GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
  GIT_TAG        9f4ce64458dfae86e1239c525ddc219c4e9e06f1 # main, 2026-02-27
  SOURCE_SUBDIR  do-not-build)
# ENet: lightweight UDP networking library (MIT license).
FetchContent_Declare(enet
  GIT_REPOSITORY https://github.com/lsalzman/enet.git
  GIT_TAG        2662c0de09e36f2a2030ccc2c528a3e4c9e8138a # v1.3.18
  SOURCE_SUBDIR  do-not-build)
FetchContent_Declare(JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG        cf16769bb0ede9c45d57d06068ff0689e9702f5c # v5.7.0
  SOURCE_SUBDIR  Build)

# Jolt Physics: build only the core library without samples or extra tools.
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)             # keep our compiler flags
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE) # match runtime with the rest of the build
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(CPP_RTTI_ENABLED ON CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(doctest tomlplusplus JoltPhysics recastnavigation enet)

# Mark third-party libraries as SYSTEM includes so their warnings do not pollute our build logs,
# while keeping our own warning levels (/W4, -Wall) strict.
function(milly_mark_system_library target)
  get_target_property(_inc ${target} INTERFACE_INCLUDE_DIRECTORIES)
  if(_inc)
    set_target_properties(${target} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_inc}")
  endif()
endfunction()
milly_mark_system_library(Jolt)

add_subdirectory(core)
add_subdirectory(client/weapons)
add_subdirectory(tests)
add_subdirectory(server)

if(NOT MILLY_CORE_ONLY)
  FetchContent_Declare(raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG        02566453880e06bec97f5b8160fa6fe1e98397ca # 6.2
    GIT_SHALLOW    FALSE)
  FetchContent_Declare(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        877ea4a7c2601c7b0f2a44e83dfac42e6470fea6 # 0.11.26
    SOURCE_SUBDIR  do-not-build)
  FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        c1aaac65e896a45f81f47a4d68f9959e0f86c859 # v1.93.0
    SOURCE_SUBDIR  do-not-build)
  FetchContent_Declare(rlimgui
    GIT_REPOSITORY https://github.com/raylib-extras/rlImGui.git
    GIT_TAG        5c17e70e98ae9f50ca94bdcad0e3b3536b46a203 # 2026-11-20 snapshot (no releases)
    SOURCE_SUBDIR  do-not-build)

  # raylib: OpenGL 4.3, no examples, no built-in audio module (audio is handled directly by miniaudio).
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(OPENGL_VERSION "4.3" CACHE STRING "" FORCE)
  set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
  set(SUPPORT_MODULE_RAUDIO OFF CACHE BOOL "" FORCE)
  set(USE_AUDIO OFF CACHE BOOL "" FORCE)

  # nanosvg: parses SVG icon assets from assets/icons (zlib license, 2026-11-24 snapshot).
  FetchContent_Declare(nanosvg
    GIT_REPOSITORY https://github.com/memononen/nanosvg.git
    GIT_TAG        239e102ec2c691f2902e20ace2ed36ee4a35cfe6 # master, 2026-11-24
    SOURCE_SUBDIR  do-not-build)

  FetchContent_MakeAvailable(raylib miniaudio imgui rlimgui nanosvg)
  milly_mark_system_library(raylib)
  add_subdirectory(client)
endif()
