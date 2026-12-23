# SPDX-License-Identifier: MIT
find_package(GTest REQUIRED)
include(GoogleTest)

add_executable(lcs-unit-tests
  unit/AudioServerTests.cpp
  unit/AudioMixerTests.cpp unit/ConfigurationTests.cpp unit/CoreTests.cpp
  unit/EncoderSelectorTests.cpp unit/GeometryTests.cpp unit/GpuDetectorTests.cpp unit/ImageEncoderTests.cpp
  unit/ImageTests.cpp unit/InterfaceTests.cpp unit/MediaFormatsTests.cpp
  unit/OutputPathTests.cpp unit/PlatformTests.cpp unit/RecordingStateTests.cpp
  unit/RecordingTests.cpp)
target_include_directories(lcs-unit-tests PRIVATE support)
target_compile_definitions(lcs-unit-tests PRIVATE LCS_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(lcs-unit-tests PRIVATE lcs_gui GTest::gtest GTest::gtest_main PkgConfig::IMAGE)
if(LCS_HAVE_WEBP)
  target_link_libraries(lcs-unit-tests PRIVATE PkgConfig::WEBP)
  target_compile_definitions(lcs-unit-tests PRIVATE LCS_HAVE_WEBP)
endif()
if(LCS_HAVE_AVIF)
  target_link_libraries(lcs-unit-tests PRIVATE PkgConfig::AVIF)
  target_compile_definitions(lcs-unit-tests PRIVATE LCS_HAVE_AVIF)
endif()
gtest_discover_tests(lcs-unit-tests DISCOVERY_TIMEOUT 60
  PROPERTIES LABELS unit TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

set(_offscreen "QT_QPA_PLATFORM=offscreen")
set(_session "${CMAKE_CURRENT_SOURCE_DIR}/support/private-session.sh")

# Real FFmpeg output, verified by ffprobe.
find_program(LCS_FFPROBE ffprobe)
add_executable(lcs-media-tests integration/MediaWriterTests.cpp)
target_include_directories(lcs-media-tests PRIVATE support)
target_link_libraries(lcs-media-tests PRIVATE lcs_application lcs_playback GTest::gtest GTest::gtest_main)
if(LCS_FFPROBE)
  gtest_discover_tests(lcs-media-tests DISCOVERY_TIMEOUT 60 PROPERTIES LABELS integration TIMEOUT 120)
else()
  message(STATUS "ffprobe not found: the media file tests are not registered")
endif()

# Widgets with simulated input.
find_package(Qt6 REQUIRED COMPONENTS Test)
add_executable(lcs-gui-tests gui/GuiTests.cpp $<TARGET_OBJECTS:lcs_resources>)
target_include_directories(lcs-gui-tests PRIVATE support)
target_link_libraries(lcs-gui-tests PRIVATE lcs_gui Qt6::Test GTest::gtest)
gtest_discover_tests(lcs-gui-tests DISCOVERY_TIMEOUT 60
  PROPERTIES LABELS gui TIMEOUT 60 ENVIRONMENT "${_offscreen}")

# Real display servers in private sessions. Exit code 77 = a server is not installed.
function(lcs_add_session_test name session label)
  add_test(NAME ${name} COMMAND "${_session}" ${session} ${ARGN})
  set_tests_properties(${name} PROPERTIES LABELS ${label} TIMEOUT 180 SKIP_RETURN_CODE 77
    ENVIRONMENT "LCS_SYSROOT=${LCS_SYSROOT}")
endfunction()

add_executable(lcs-x11-tests integration/X11Tests.cpp)
target_include_directories(lcs-x11-tests PRIVATE support)
target_link_libraries(lcs-x11-tests PRIVATE lcs_application lcs_desktop lcs_capture PkgConfig::XCB GTest::gtest)
lcs_add_session_test(X11Capture x11 integration $<TARGET_FILE:lcs-x11-tests>)

if(LCS_HAVE_WAYLAND)
  add_executable(lcs-wayland-tests integration/WaylandTests.cpp)
  target_include_directories(lcs-wayland-tests PRIVATE support)
  target_link_libraries(lcs-wayland-tests PRIVATE lcs_application lcs_capture GTest::gtest GTest::gtest_main)
  lcs_add_session_test(WaylandCapture wayland integration $<TARGET_FILE:lcs-wayland-tests>)
endif()

add_executable(lcs-portal-tests integration/PortalTests.cpp)
target_include_directories(lcs-portal-tests PRIVATE support)
target_link_libraries(lcs-portal-tests PRIVATE lcs_application lcs_desktop lcs_capture Qt6::Gui GTest::gtest)
lcs_add_session_test(PortalAndPipeWire wayland-portal integration $<TARGET_FILE:lcs-portal-tests> "--gtest_filter=RealPortal.*")
foreach(mode allow deny silent shortcuts)
  lcs_add_session_test(PortalMock_${mode} x11 integration env MOCK_MODE=${mode}
    "${CMAKE_CURRENT_SOURCE_DIR}/support/mock-portal.py" $<TARGET_FILE:lcs-portal-tests> "--gtest_filter=MockPortal.*")
endforeach()

add_executable(lcs-audio-tests integration/AudioTests.cpp)
target_include_directories(lcs-audio-tests PRIVATE support)
target_link_libraries(lcs-audio-tests PRIVATE lcs_configuration lcs_audio GTest::gtest GTest::gtest_main)
if(LCS_HAVE_JACK)
  target_link_libraries(lcs-audio-tests PRIVATE PkgConfig::JACK)
  target_compile_definitions(lcs-audio-tests PRIVATE LCS_HAVE_JACK)
endif()
foreach(server pulseaudio pipewire jack alsa)
  lcs_add_session_test(Audio_${server} x11 integration env LCS_AUDIO=${server}
    "${CMAKE_CURRENT_SOURCE_DIR}/support/audio-session.sh" ${server} $<TARGET_FILE:lcs-audio-tests>)
  # Sound runs in real time: without real-time priority, the private servers skip cycles
  # when other tests use all processors.
  set_tests_properties(Audio_${server} PROPERTIES RUN_SERIAL TRUE)
endforeach()

# The finished program: exit codes, finalized recordings after a signal, single instance.
if(LCS_FFPROBE)
  foreach(part command-line signals instance)
    lcs_add_session_test(Program_${part} x11 integration
      "${CMAKE_CURRENT_SOURCE_DIR}/integration/test-program.sh" $<TARGET_FILE:linux-capture-studio> ${part})
  endforeach()
endif()

# Figures are printed as "PERF ..." lines; run alone so that they mean something.
add_executable(lcs-performance-tests performance/PerformanceTests.cpp)
target_include_directories(lcs-performance-tests PRIVATE support)
target_link_libraries(lcs-performance-tests PRIVATE lcs_application GTest::gtest GTest::gtest_main)
add_test(NAME Performance COMMAND lcs-performance-tests)
set_tests_properties(Performance PROPERTIES LABELS performance TIMEOUT 180 RUN_SERIAL TRUE)

# The installer in throwaway home directories.
find_package(Python3 COMPONENTS Interpreter)
add_test(NAME Installer COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/installation/test-install.sh" "${PROJECT_BINARY_DIR}")
add_test(NAME ShortcutRegistration
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/installation/test_shortcuts.py")
set_tests_properties(Installer ShortcutRegistration PROPERTIES LABELS installation TIMEOUT 240
  ENVIRONMENT "LCS_SYSROOT=${LCS_SYSROOT}")
