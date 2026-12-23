# SPDX-License-Identifier: MIT
# One static library per architectural layer; link dependencies encode the
# allowed dependency direction (docs/ARCHITECTURE.md).

add_library(lcs_domain STATIC
  core/Error.cpp core/Logger.cpp
  domain/Capture.cpp domain/Image.cpp domain/MediaFormats.cpp domain/OutputPath.cpp
  domain/RecordingState.cpp)
target_link_libraries(lcs_domain PUBLIC lcs_settings Threads::Threads)

add_library(lcs_encoding STATIC
  encoding/image/ImageEncoder.cpp encoding/image/PngEncoder.cpp encoding/image/JpegEncoder.cpp
  encoding/image/BmpEncoder.cpp encoding/image/TiffEncoder.cpp
  $<$<BOOL:${LCS_HAVE_WEBP}>:encoding/image/WebpEncoder.cpp>
  $<$<BOOL:${LCS_HAVE_AVIF}>:encoding/image/AvifEncoder.cpp>
  encoding/video/EncoderSelector.cpp encoding/video/GpuDetector.cpp encoding/video/FfmpegCommon.cpp
  encoding/video/VideoEncoder.cpp encoding/video/AudioEncoder.cpp
  encoding/video/FfmpegMediaWriter.cpp)
target_link_libraries(lcs_encoding PUBLIC lcs_domain PRIVATE PkgConfig::LIBAV PkgConfig::IMAGE)
foreach(feature WEBP AVIF)
  if(LCS_HAVE_${feature})
    target_link_libraries(lcs_encoding PRIVATE PkgConfig::${feature})
    target_compile_definitions(lcs_encoding PRIVATE LCS_HAVE_${feature})
  endif()
endforeach()

add_library(lcs_audio STATIC audio/AudioMixer.cpp audio/AudioServer.cpp audio/PulseAudioBackend.cpp
  $<$<BOOL:${LCS_HAVE_PIPEWIRE}>:audio/PipeWireAudioBackend.cpp>
  $<$<BOOL:${LCS_HAVE_JACK}>:audio/JackAudioBackend.cpp>
  $<$<BOOL:${LCS_HAVE_ALSA}>:audio/AlsaAudioBackend.cpp>)
target_link_libraries(lcs_audio PUBLIC lcs_domain PRIVATE PkgConfig::PULSE)
foreach(feature PIPEWIRE JACK ALSA)
  if(LCS_HAVE_${feature})
    target_link_libraries(lcs_audio PRIVATE PkgConfig::${feature})
    target_compile_definitions(lcs_audio PRIVATE LCS_HAVE_${feature})
  endif()
endforeach()
if(LCS_HAVE_JACK) # The JACK server dictates its sample rate.
  target_link_libraries(lcs_audio PRIVATE PkgConfig::LIBAV)
endif()

add_library(lcs_playback STATIC playback/AudioSink.cpp playback/MediaInfo.cpp
  playback/MediaPlayer.cpp
  playback/PictureLoader.cpp playback/StreamDecoder.cpp)
target_link_libraries(lcs_playback PUBLIC lcs_domain
  PRIVATE lcs_encoding PkgConfig::LIBAV PkgConfig::PULSE_SIMPLE)
foreach(feature ALSA AVIF)
  if(LCS_HAVE_${feature})
    target_link_libraries(lcs_playback PRIVATE PkgConfig::${feature})
    target_compile_definitions(lcs_playback PRIVATE LCS_HAVE_${feature})
  endif()
endforeach()

add_library(lcs_capture STATIC
  capture/PacedVideoCapture.cpp
  capture/x11/XcbConnection.cpp capture/x11/X11Desktop.cpp capture/x11/X11FrameGrabber.cpp
  capture/x11/X11CaptureBackend.cpp
  $<$<BOOL:${LCS_HAVE_PIPEWIRE}>:capture/pipewire/PipeWireVideoStream.cpp>)
target_link_libraries(lcs_capture PUBLIC lcs_domain PRIVATE PkgConfig::XCB)
if(LCS_HAVE_PIPEWIRE)
  target_link_libraries(lcs_capture PRIVATE PkgConfig::PIPEWIRE)
  target_compile_definitions(lcs_capture PUBLIC LCS_HAVE_PIPEWIRE)
endif()

add_library(lcs_portal STATIC
  capture/portal/PortalClient.h capture/portal/PortalClient.cpp
  capture/portal/ScreenCastSession.h capture/portal/ScreenCastSession.cpp
  capture/portal/PortalCaptureBackend.cpp)
target_link_libraries(lcs_portal PUBLIC lcs_capture Qt6::Core Qt6::DBus PRIVATE Qt6::Gui)

if(LCS_HAVE_WAYLAND)
  set(_generated "${CMAKE_CURRENT_BINARY_DIR}/wayland")
  file(MAKE_DIRECTORY "${_generated}")
  foreach(protocol wlr-screencopy-unstable-v1 ext-image-copy-capture-v1
      ext-image-capture-source-v1 ext-foreign-toplevel-list-v1 xdg-output-unstable-v1)
    set(_xml "${PROJECT_SOURCE_DIR}/protocols/${protocol}.xml")
    add_custom_command(
      OUTPUT "${_generated}/${protocol}.h" "${_generated}/${protocol}.c"
      COMMAND "${WAYLAND_SCANNER}" client-header "${_xml}" "${_generated}/${protocol}.h"
      COMMAND "${WAYLAND_SCANNER}" private-code "${_xml}" "${_generated}/${protocol}.c"
      DEPENDS "${_xml}" VERBATIM)
    list(APPEND _protocol_sources "${_generated}/${protocol}.h" "${_generated}/${protocol}.c")
  endforeach()
  add_library(lcs_wayland_protocols STATIC ${_protocol_sources})
  target_include_directories(lcs_wayland_protocols SYSTEM PUBLIC "${_generated}")
  target_link_libraries(lcs_wayland_protocols PUBLIC PkgConfig::WAYLAND)
  target_sources(lcs_capture PRIVATE capture/wayland/WaylandConnection.cpp
    capture/wayland/WaylandGrabbers.cpp capture/wayland/WaylandCaptureBackend.cpp)
  target_link_libraries(lcs_capture PRIVATE lcs_wayland_protocols)
  target_compile_definitions(lcs_capture PUBLIC LCS_HAVE_WAYLAND)
endif()

add_library(lcs_application STATIC
  application/OutputPolicy.cpp application/ScreenshotService.cpp application/RecordingSession.cpp)
target_link_libraries(lcs_application PUBLIC lcs_capture lcs_audio lcs_encoding)

add_library(lcs_platform STATIC platform/Environment.cpp platform/BackendSelector.cpp)
target_link_libraries(lcs_platform PUBLIC lcs_domain)

add_library(lcs_configuration STATIC configuration/Settings.cpp configuration/SettingsStore.cpp)
target_link_libraries(lcs_configuration PUBLIC lcs_domain Qt6::Core)

add_library(lcs_services STATIC
  application/HistoryRepository.cpp application/JobFactory.cpp
  diagnostics/DiagnosticReport.cpp)
target_link_libraries(lcs_services
  PUBLIC lcs_application lcs_configuration lcs_platform lcs_portal PRIVATE PkgConfig::LIBAV)

add_library(lcs_desktop STATIC
  desktop/Autostart.cpp desktop/ExternalApplications.cpp desktop/Notifier.cpp
  desktop/SingleInstance.h desktop/SingleInstance.cpp
  desktop/GlobalShortcuts.h desktop/X11Shortcuts.cpp
  desktop/PortalShortcuts.h desktop/PortalShortcuts.cpp)
target_link_libraries(lcs_desktop
  PUBLIC lcs_domain lcs_portal Qt6::Core Qt6::DBus PRIVATE Qt6::Gui PkgConfig::XCB)

add_library(lcs_gui STATIC
  cli/CommandLine.h cli/CommandLine.cpp
  gui/AppController.h gui/AppController.cpp gui/Application.h gui/Application.cpp
  gui/AudioSelector.cpp gui/CapturePanel.h gui/CapturePanel.cpp gui/FileActions.h gui/FileActions.cpp gui/Forms.h
  gui/GalleryPage.h gui/GalleryPage.cpp gui/Icons.cpp gui/ImagePage.cpp gui/InfoPages.cpp gui/MainWindow.h
  gui/MediaInfoPanel.h gui/MediaInfoPanel.cpp gui/MediaViewer.h gui/MediaViewer.cpp
  gui/MainWindow.cpp gui/Pages.h gui/RecordingIndicator.h gui/RecordingIndicator.cpp
  gui/RegionModel.cpp gui/RegionSelector.h gui/RegionSelector.cpp gui/SettingsPage.h
  gui/SettingsPage.cpp gui/TargetSelector.h gui/TargetSelector.cpp gui/Text.cpp
  gui/TrayController.h gui/TrayController.cpp gui/VideoPage.cpp)
target_link_libraries(lcs_gui PUBLIC lcs_services lcs_desktop lcs_playback Qt6::Widgets)

add_executable(linux-capture-studio main.cpp $<TARGET_OBJECTS:lcs_resources>)
target_link_libraries(linux-capture-studio PRIVATE lcs_gui)
set_target_properties(linux-capture-studio PROPERTIES OUTPUT_NAME "${LCS_EXECUTABLE}")
install(TARGETS linux-capture-studio RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
