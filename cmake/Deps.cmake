# SPDX-License-Identifier: MIT
# The "deps" target: installs the dependencies that the detected distribution and
# release need (scripts/install-deps.sh). Every other target depends on it.
#
# Included before project(), because even the compiler may be missing. In that case
# the build tree contains only "deps"; building it installs the packages and
# configures the tree again.
option(LCS_MANAGE_DEPS "Provide the deps target and make all targets depend on it (packagers: OFF)" ON)
set(LCS_DEPS_READY ON)

set(_lcs_deps "${CMAKE_COMMAND}" -E env "LCS_SYSROOT=${LCS_SYSROOT}"
  "${CMAKE_CURRENT_SOURCE_DIR}/scripts/install-deps.sh")
if(LCS_MANAGE_DEPS)
  execute_process(COMMAND ${_lcs_deps} --check --quiet --groups build
    RESULT_VARIABLE _lcs_deps_result OUTPUT_VARIABLE _lcs_deps_output ERROR_VARIABLE _lcs_deps_output)
  if(NOT _lcs_deps_result EQUAL 0)
    set(LCS_DEPS_READY OFF)
    message(WARNING "Dependencies are missing:\n${_lcs_deps_output}\n"
      "Only the target 'deps' is available. Run 'cmake --build ${CMAKE_BINARY_DIR}' to install them.")
  endif()
endif()

# Adds the deps target; call after project().
function(lcs_add_deps_target)
  if(NOT LCS_MANAGE_DEPS)
    return()
  endif()
  if(LCS_DEPS_READY)
    add_custom_target(deps COMMAND ${_lcs_deps} --quiet USES_TERMINAL VERBATIM
      COMMENT "Checking the dependencies of this distribution")
  else()
    add_custom_target(deps ALL COMMAND ${_lcs_deps}
      COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_SOURCE_DIR}" -B "${CMAKE_BINARY_DIR}"
      COMMAND "${CMAKE_COMMAND}" -E echo "Dependencies are ready; run the build again."
      USES_TERMINAL VERBATIM COMMENT "Installing the dependencies of this distribution")
  endif()
endfunction()

# Makes every target of this directory and its subdirectories depend on deps.
function(lcs_depend_on_deps directory)
  if(NOT LCS_MANAGE_DEPS)
    return()
  endif()
  get_property(_targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_target IN LISTS _targets)
    if(NOT _target STREQUAL "deps")
      add_dependencies(${_target} deps)
    endif()
  endforeach()
  get_property(_children DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
  foreach(_child IN LISTS _children)
    lcs_depend_on_deps("${_child}")
  endforeach()
endfunction()
