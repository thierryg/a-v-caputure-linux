# SPDX-License-Identifier: MIT
# Locates third-party libraries. See docs/OPEN_SOURCE_LICENSE_ANALYSIS.md for licenses.
find_package(Threads REQUIRED)
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Widgets DBus LinguistTools)
find_package(PkgConfig REQUIRED)

pkg_check_modules(XCB REQUIRED IMPORTED_TARGET
  xcb xcb-shm xcb-randr xcb-composite xcb-xfixes xcb-keysyms)
pkg_check_modules(LIBAV REQUIRED IMPORTED_TARGET
  libavcodec>=58.91 libavformat>=58.45 libavutil>=56.51 libswscale libswresample)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
pkg_check_modules(PULSE_SIMPLE REQUIRED IMPORTED_TARGET libpulse-simple)
pkg_check_modules(IMAGE REQUIRED IMPORTED_TARGET libpng libjpeg libtiff-4 zlib)

# lcs_optional(<FEATURE> <pkg-config module>...): honors LCS_WITH_<FEATURE>.
macro(lcs_optional feature)
  set(LCS_HAVE_${feature} OFF)
  if(NOT LCS_WITH_${feature} STREQUAL "OFF")
    if(LCS_WITH_${feature} STREQUAL "ON")
      pkg_check_modules(${feature} REQUIRED IMPORTED_TARGET ${ARGN})
    else()
      pkg_check_modules(${feature} IMPORTED_TARGET ${ARGN})
    endif()
    if(${feature}_FOUND)
      set(LCS_HAVE_${feature} ON)
    endif()
  endif()
  message(STATUS "${feature} support: ${LCS_HAVE_${feature}}")
endmacro()

lcs_optional(PIPEWIRE libpipewire-0.3>=0.3.40 libspa-0.2)
lcs_optional(JACK jack)
lcs_optional(ALSA alsa>=1.1)
lcs_optional(WAYLAND wayland-client>=1.18)
find_program(WAYLAND_SCANNER wayland-scanner)
if(NOT WAYLAND_SCANNER)
  if(LCS_WITH_WAYLAND STREQUAL "ON")
    message(FATAL_ERROR "LCS_WITH_WAYLAND requires wayland-scanner")
  endif()
  set(LCS_HAVE_WAYLAND OFF)
endif()
lcs_optional(WEBP libwebp)
lcs_optional(AVIF libavif)
