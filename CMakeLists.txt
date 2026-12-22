# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.22)

# --- Product identity: the single place to change when renaming the product. ---
set(LCS_APP_NAME "Linux Capture Studio")
set(LCS_EXECUTABLE "linux-capture-studio")
set(LCS_APP_ID "org.linuxcapture.Studio")
set(LCS_DBUS_PATH "/org/linuxcapture/Studio")

# Optional rootless sysroot created by scripts/bootstrap-sysroot.sh.
set(LCS_SYSROOT "" CACHE PATH "Directory with unpacked development packages (optional)")
if(LCS_SYSROOT)
  file(GLOB _lcs_pkgconfig "${LCS_SYSROOT}/usr/lib/*/pkgconfig")
  string(REPLACE ";" ":" _lcs_pkgconfig "${_lcs_pkgconfig}")
  set(ENV{PKG_CONFIG_PATH} "${_lcs_pkgconfig}:$ENV{PKG_CONFIG_PATH}")
  list(PREPEND CMAKE_PREFIX_PATH "${LCS_SYSROOT}/usr")
endif()

include(cmake/Deps.cmake)
if(NOT LCS_DEPS_READY)
  project(linux-capture-studio LANGUAGES NONE)
  lcs_add_deps_target()
  return()
endif()

include(cmake/SelectCompiler.cmake)
project(linux-capture-studio
  VERSION 1.0.0
  DESCRIPTION "Screen capture and video recording for the Linux desktop"
  HOMEPAGE_URL "https://github.com/thierryg/a-v-caputure-linux"
  LANGUAGES C CXX)
lcs_add_deps_target()

option(LCS_BUILD_TESTS "Build the test suite" ON)
option(LCS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(LCS_COVERAGE "Instrument for code coverage" OFF)
set(LCS_SANITIZER "" CACHE STRING "Sanitizer list, e.g. address,undefined or thread")
foreach(feature PIPEWIRE JACK ALSA WAYLAND WEBP AVIF)
  set(LCS_WITH_${feature} AUTO CACHE STRING "Enable ${feature} support: AUTO, ON, or OFF")
  set_property(CACHE LCS_WITH_${feature} PROPERTY STRINGS AUTO ON OFF)
endforeach()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(GNUInstallDirs)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
include(CompilerSettings)

configure_file(src/core/ProjectInfo.h.in generated/core/ProjectInfo.h @ONLY)

add_subdirectory(src)
add_subdirectory(resources)

if(LCS_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

lcs_depend_on_deps("${CMAKE_CURRENT_SOURCE_DIR}")
