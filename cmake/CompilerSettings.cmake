# SPDX-License-Identifier: MIT
# Interface target carrying warnings, hardening, sanitizers, and coverage flags.
include(CheckCXXCompilerFlag)

add_library(lcs_settings INTERFACE)
target_compile_features(lcs_settings INTERFACE cxx_std_20)
target_include_directories(lcs_settings INTERFACE
  "${PROJECT_SOURCE_DIR}/src" "${PROJECT_BINARY_DIR}/generated")
target_compile_options(lcs_settings INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wcast-align -Wunused -Wimplicit-fallthrough
  $<$<COMPILE_LANGUAGE:CXX>:-Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual>)
target_compile_definitions(lcs_settings INTERFACE
  QT_NO_CAST_FROM_ASCII QT_NO_CAST_TO_ASCII QT_NO_FOREACH)
if(LCS_WARNINGS_AS_ERRORS)
  target_compile_options(lcs_settings INTERFACE -Werror)
endif()

if(LCS_SANITIZER)
  target_compile_options(lcs_settings INTERFACE
    -fsanitize=${LCS_SANITIZER} -fno-omit-frame-pointer)
  target_link_options(lcs_settings INTERFACE -fsanitize=${LCS_SANITIZER})
elseif(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_options(lcs_settings INTERFACE -fstack-protector-strong -U_FORTIFY_SOURCE
    -D_FORTIFY_SOURCE=2)
  target_link_options(lcs_settings INTERFACE -Wl,-z,relro -Wl,-z,now)
endif()
if(LCS_COVERAGE)
  target_compile_options(lcs_settings INTERFACE --coverage -O0)
  target_link_options(lcs_settings INTERFACE --coverage)
endif()

# GCC takes the assembler and the linker from PATH. Another toolchain that comes first there,
# such as Linuxbrew, does not search the library directories of the distribution. Both tools
# must come from the same binutils release: a newer assembler emits relocations that an older
# linker relaxes incorrectly.
get_filename_component(_lcs_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-prog-name=ld
  OUTPUT_VARIABLE _lcs_ld OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(_lcs_ld STREQUAL "ld")
  execute_process(COMMAND sh -c "command -v ld" OUTPUT_VARIABLE _lcs_ld OUTPUT_STRIP_TRAILING_WHITESPACE)
endif()
if(_lcs_compiler_dir MATCHES "^(/usr)?/bin$" AND EXISTS /usr/bin/ld AND NOT _lcs_ld MATCHES "^(/usr)?/bin/")
  message(STATUS "Using /usr/bin/ld and /usr/bin/as instead of ${_lcs_ld}")
  target_compile_options(lcs_settings INTERFACE -B/usr/bin)
  target_link_options(lcs_settings INTERFACE -B/usr/bin)
endif()
if(LCS_SYSROOT)
  # Transitive dependencies of sysroot libraries are found through DT_RPATH.
  file(GLOB _lcs_libdirs "${LCS_SYSROOT}/usr/lib/*-linux-gnu")
  target_link_options(lcs_settings INTERFACE -Wl,--disable-new-dtags -Wl,-rpath,${_lcs_libdirs})
endif()
