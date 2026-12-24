# MSS PES FORGE — Top level build
# C++20, modular: mss_core (pure C++20 + SQLite) -> mss_cli / mss_tests / mss_forge (Qt6 UI)
cmake_minimum_required(VERSION 3.24)
project(MSS_PES_FORGE VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# MSVC: /utf-8 keeps non-ASCII string literals (Arabic UI text, Japanese/UTF-8 player names in
# tests) byte-exact; /permissive- catches the same errors GCC/clang do.
if(MSVC)
  add_compile_options(/utf-8 /permissive- /EHsc)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES)
endif()

option(MSS_BUILD_CORE   "Build mss_core library"        ON)
option(MSS_BUILD_CLI    "Build mss_cli headless tool"   ON)
option(MSS_BUILD_TESTS  "Build unit tests"              ON)
option(MSS_BUILD_UI     "Build Qt6 desktop UI (auto-skipped if Qt6 not found)" ON)
option(MSS_WITH_OPENCV  "Use OpenCV in core when available" OFF)
option(MSS_WITH_ONNX    "Use ONNX Runtime (needs ONNX Runtime_ROOT)" OFF)

include(GNUInstallDirs)
find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

add_subdirectory(src/core)

option(MSS_BUILD_CPKTOOL "Build the standalone cpktool console utility" ON)
if(MSS_BUILD_CPKTOOL)
  add_subdirectory(tools/cpktool)
endif()

if(MSS_BUILD_CLI)
  add_subdirectory(src/cli)
endif()

if(MSS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

if(MSS_BUILD_UI)
  find_package(Qt6 COMPONENTS Widgets OpenGLWidgets QUIET)
  if(Qt6_FOUND)
    message(STATUS "Qt6 found — building MSS PES FORGE desktop UI")
    add_subdirectory(src/ui)
  else()
    message(WARNING "Qt6 NOT found — UI skipped on this machine. "
      "Core/CLI/tests still build. On Windows install Qt6 (or use vcpkg) and re-run CMake.")
  endif()
endif()

message(STATUS "MSS PES FORGE ${PROJECT_VERSION} — build type: ${CMAKE_BUILD_TYPE}")
