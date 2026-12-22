# SPDX-License-Identifier: MIT
# Compiles the icon and the translations into objects that each executable links.
# Objects, not a static library: the linker would drop the unreferenced initializers.
set(_ts "")
set(_entries "")
foreach(language fr es de nl pt it)
  list(APPEND _ts "${CMAKE_CURRENT_SOURCE_DIR}/i18n/lcs_${language}.ts")
  string(APPEND _entries "<file>lcs_${language}.qm</file>")
endforeach()
qt6_add_translation(_qm ${_ts}) # Written to CMAKE_CURRENT_BINARY_DIR, next to the .qrc.
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/translations.qrc"
  CONTENT "<RCC><qresource prefix=\"/i18n\">${_entries}</qresource></RCC>\n" @ONLY)
qt6_add_resources(_sources "${CMAKE_CURRENT_BINARY_DIR}/translations.qrc"
  "${CMAKE_CURRENT_SOURCE_DIR}/resources.qrc")
add_library(lcs_resources OBJECT ${_sources} ${_qm})
target_link_libraries(lcs_resources PRIVATE Qt6::Core)

# --- Files of an installation -------------------------------------------------
# An absolute Exec survives sessions whose PATH lacks ~/.local/bin.
set(LCS_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/${LCS_EXECUTABLE}")
configure_file(desktop/desktop.in "${LCS_APP_ID}.desktop" @ONLY)
configure_file(desktop/metainfo.xml.in "${LCS_APP_ID}.metainfo.xml" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${LCS_APP_ID}.desktop"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${LCS_APP_ID}.metainfo.xml"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
install(FILES "icons/${LCS_APP_ID}.svg"
  DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
foreach(size 48 128 256)
  install(FILES "icons/app-${size}.png" RENAME "${LCS_APP_ID}.png"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps")
endforeach()
# Tools used after the installation; the templates let system-integration.sh run anywhere.
set(_tools "${CMAKE_INSTALL_DATADIR}/${LCS_EXECUTABLE}")
install(PROGRAMS "${PROJECT_SOURCE_DIR}/scripts/uninstall.sh" DESTINATION "${CMAKE_INSTALL_BINDIR}"
  RENAME "${LCS_EXECUTABLE}-uninstall")
install(PROGRAMS "${PROJECT_SOURCE_DIR}/scripts/system-integration.sh"
  "${PROJECT_SOURCE_DIR}/scripts/shortcuts.py" DESTINATION "${_tools}")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/packaging/system" DESTINATION "${_tools}")
configure_file(man/program.1.in "${LCS_EXECUTABLE}.1" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${LCS_EXECUTABLE}.1" DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/${LCS_EXECUTABLE}")
