# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

include(GNUInstallDirs)
include(FissionPackaging)

qt_add_executable(fission359 MACOSX_BUNDLE src/main.cpp src/simulate.cpp)

set(FISSION_QML_FILES
  qml/Main.qml qml/NoticeCard.qml qml/ExportCard.qml qml/VersionsCard.qml qml/SvgImportCard.qml qml/ImageImportCard.qml qml/SliderBar.qml qml/SettingsPage.qml qml/FirstRunCard.qml qml/StartPage.qml qml/StartTile.qml qml/MeasureTipsCard.qml qml/CommandCatalog.qml qml/CommandPalette.qml qml/TooltipCard.qml qml/MessageCatalog.qml qml/RecipeSentences.qml qml/FileNotices.qml qml/AboutWindow.qml qml/AppMenu.qml qml/BedLabels.qml qml/Btn.qml qml/DocTabs.qml
  qml/Float.qml qml/Focusring.qml qml/HistoryPanel.qml qml/Icon.qml qml/IconBtn.qml qml/InfoRow.qml qml/LeftPanel.qml
  qml/PartTile.qml qml/PartDragLayer.qml qml/GroupRow.qml qml/MeasureRow.qml qml/KitPanel.qml qml/KitTile.qml qml/KitNote.qml qml/KitCombinations.qml qml/FoldButton.qml qml/Logo.qml qml/MenuStrip.qml qml/NativeMenuBar.qml qml/NavButton.qml
  qml/NumberField.qml qml/ValueInput.qml qml/ValueExplanation.qml qml/ColorField.qml qml/FilamentWords.qml qml/ShareCard.qml qml/ContextBar.qml qml/RecipeRow.qml qml/RowMenu.qml qml/MarkerLine.qml qml/BodyHeader.qml qml/PanelHeader.qml qml/PanelGrip.qml qml/RightPanel.qml qml/Section.qml qml/Segmented.qml
  qml/OwnPartCard.qml
  qml/StatusBar.qml qml/SnapControl.qml qml/ToolButton3D.qml qml/TreeRow.qml qml/Txt.qml qml/ViewCube.qml
  qml/ViewOverlay.qml qml/ShapeCatalog.qml qml/ShapeFlyout.qml qml/Toggle.qml qml/HandleLayer.qml qml/GizmoLayer.qml qml/RotateLayer.qml qml/ScaleLayer.qml qml/DistanceLayer.qml qml/CutLayer.qml qml/SplitPlaneLayer.qml qml/RepairGhostLayer.qml qml/ProblemPlaceLayer.qml qml/EdgeGripLayer.qml qml/FaceArrowLayer.qml qml/LoadArrowLayer.qml qml/CombineCatalog.qml qml/CombineFlyout.qml qml/CheckFlyout.qml qml/DecorCatalog.qml qml/DecorTile.qml qml/MeasureCard.qml qml/MeasureLayer.qml qml/MeasuresPanel.qml qml/AlignLayer.qml qml/ToolCatalog.qml qml/SketchToolCatalog.qml qml/SketchFlyout.qml qml/SketchLayer.qml qml/SketchMeasureLayer.qml qml/StyleButton.qml qml/WordField.qml qml/LinesField.qml qml/FontField.qml qml/icons.js qml/clearplace.js qml/SectionCard.qml qml/PrintCheckCard.qml qml/OrientationCard.qml qml/SectionGripLayer.qml qml/RegionGripLayer.qml qml/DecorateFlyout.qml qml/DeformAxisLayer.qml qml/GeneratorCatalog.qml qml/GeneratorPanel.qml
  qml/MissionGuide.qml qml/MissionPointer.qml qml/MissionTile.qml)

qt_add_qml_module(fission359
  URI Fission359
  VERSION 1.0
  QML_FILES ${FISSION_QML_FILES}
  # The module directory "Fission359" would collide with the executable "fission359" on
  # case-insensitive file systems (macOS), so it gets its own parent directory.
  OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml-modules/Fission359")

# The interface font (IBM Plex, SIL Open Font License 1.1) is part of the program.
qt_add_resources(fission359 "fonts"
  PREFIX "/fission/fonts"
  BASE resources/fonts
  FILES
    resources/fonts/IBMPlexSans-Regular.ttf resources/fonts/IBMPlexSans-Medium.ttf
    resources/fonts/IBMPlexSans-SemiBold.ttf resources/fonts/IBMPlexSans-Bold.ttf
    resources/fonts/IBMPlexMono-Regular.ttf resources/fonts/IBMPlexMono-Medium.ttf
    resources/fonts/IBMPlexMono-SemiBold.ttf
    # the styles lettering can use: bold and italic of both families
    resources/fonts/IBMPlexSans-Italic.ttf resources/fonts/IBMPlexSans-BoldItalic.ttf
    resources/fonts/IBMPlexMono-Bold.ttf resources/fonts/IBMPlexMono-Italic.ttf
    resources/fonts/IBMPlexMono-BoldItalic.ttf)

# The examples of the start page (made by the hidden test "write the example files").
qt_add_resources(fission359 "examples"
  PREFIX "/fission/examples"
  BASE resources/examples
  FILES resources/examples/box-with-hole.fission resources/examples/keychain.fission
        resources/examples/star.fission resources/examples/box-with-lid.fission)

# The missions (AP-5.1): a new one is a new file here, nothing else has to change.
file(GLOB _fission_missions CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
     "${CMAKE_CURRENT_SOURCE_DIR}/resources/missions/*.json")
qt_add_resources(fission359 "missions"
  PREFIX "/fission/missions"
  BASE resources/missions
  FILES ${_fission_missions})

# Texts are English in the source (qsTr); the German translation is a Qt Linguist file.
# `cmake --build <dir> --target update_translations` refreshes the .ts files from the sources.
set(_fission_tr_sources src/main.cpp)
foreach(_qml IN LISTS FISSION_QML_FILES)
  list(APPEND _fission_tr_sources "${CMAKE_CURRENT_SOURCE_DIR}/${_qml}")
endforeach()
qt_add_translations(fission359
  TS_FILES i18n/fission359_de.ts i18n/fission359_en.ts
  SOURCES ${_fission_tr_sources}
  RESOURCE_PREFIX "/i18n"
  LUPDATE_OPTIONS -no-obsolete -locations none)

# The app wires the layers together. Kernel implementations are linked here only,
# so that no other layer can depend on them.
target_link_libraries(fission359 PRIVATE
  Qt6::Core Qt6::Gui Qt6::Quick Qt6::Qml
  fission_core fission_ui fission_services spdlog::spdlog
  fission_geometry_occt fission_geometry_mesh fission_geometry_sketch
  fission_features fission_io fission_analysis)

fission_apply_compiler_options(fission359)

# The application ID is the name under which the desktop knows the app (Wayland app-id,
# D-Bus, .desktop file); main.cpp reads it from here.
target_compile_definitions(fission359 PRIVATE FISSION_APP_ID="${FISSION_APP_ID}")

# --- Packaging (AP-0.7, ADR-0006) -------------------------------------------------------
# macOS: Fission359.app is built in the build tree; scripts/package finishes it
# (macdeployqt, ad-hoc signature, .dmg). Linux: `cmake --install` creates a FHS tree that
# scripts/package turns into an AppImage and a Flatpak.
set(FISSION_BUNDLE_EXECUTABLE fission359)

# vcpkg's Qt has no qmake, but linuxdeploy's Qt plugin asks `qmake -query` where Qt lives. This
# shim answers from the paths CMake found (also correct for apt and Homebrew Qt).
set(_qmlscanner_dir "")
if(TARGET Qt6::qmlimportscanner)
  set(_qmlscanner_dir "$<TARGET_FILE_DIR:Qt6::qmlimportscanner>")
endif()
set(_qt_prefix "${QT6_INSTALL_PREFIX}")
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/qmake-shim" CONTENT
"#!/bin/sh
# Generated by CMake (apps/fission359/CMakeLists.txt): answers qmake -query for the packaging tools.
vars() {
cat <<'EOT'
QT_VERSION:${Qt6_VERSION}
QT_INSTALL_PREFIX:${_qt_prefix}
QT_HOST_PREFIX:${_qt_prefix}
QT_INSTALL_ARCHDATA:${_qt_prefix}/${QT6_INSTALL_ARCHDATA}
QT_INSTALL_DATA:${_qt_prefix}/${QT6_INSTALL_DATA}
QT_INSTALL_BINS:${_qt_prefix}/${QT6_INSTALL_BINS}
QT_HOST_BINS:${_qt_prefix}/${QT6_INSTALL_BINS}
QT_INSTALL_LIBS:${_qt_prefix}/${QT6_INSTALL_LIBS}
QT_HOST_LIBS:${_qt_prefix}/${QT6_INSTALL_LIBS}
QT_INSTALL_LIBEXECS:${_qmlscanner_dir}
QT_HOST_LIBEXECS:${_qmlscanner_dir}
QT_INSTALL_PLUGINS:${_qt_prefix}/${QT6_INSTALL_PLUGINS}
QT_INSTALL_IMPORTS:${_qt_prefix}/${QT6_INSTALL_QML}
QT_INSTALL_QML:${_qt_prefix}/${QT6_INSTALL_QML}
QT_INSTALL_TRANSLATIONS:${_qt_prefix}/${QT6_INSTALL_TRANSLATIONS}
EOT
}
case \"\$1\" in
  -query) if [ -n \"\$2\" ]; then vars | sed -n \"s/^\$2://p\"; else vars; fi ;;
  -v|-version|--version) echo \"QMake version 3.1\"; echo \"Using Qt version ${Qt6_VERSION}\" ;;
esac
"
  FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# Facts the packaging scripts need (paths differ between Homebrew/apt Qt and vcpkg Qt).
set(_qt_deploy_tool "")
if(APPLE AND TARGET Qt6::macdeployqt)
  set(_qt_deploy_tool "$<TARGET_FILE:Qt6::macdeployqt>")
endif()
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/package-env.sh" CONTENT
"# Generated by CMake (apps/fission359/CMakeLists.txt); read by packaging/*/package.sh
FISSION_APP_ID='${FISSION_APP_ID}'
FISSION_APP_NAME='${FISSION_APP_NAME}'
FISSION_VERSION='${PROJECT_VERSION}'
FISSION_MACOS_MIN_VERSION='${FISSION_MACOS_MIN_VERSION}'
FISSION_QML_DIR='${CMAKE_CURRENT_SOURCE_DIR}/qml'
FISSION_BINARY_DIR='${CMAKE_BINARY_DIR}'
FISSION_VCPKG_LIB_DIR='${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/lib'
FISSION_QT_PREFIX='${QT6_INSTALL_PREFIX}'
FISSION_QT_PLUGINS='${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}'
FISSION_MACDEPLOYQT='${_qt_deploy_tool}'
")

if(EMSCRIPTEN)
  # Browser version (AP-6.7b4, ADR-0014, Festlegung 4 of AP-6.7): memory may grow up to 4 GB, a
  # pool of 8 threads made ready before the start (the recalculation needs at most 4, Qt and
  # the save worker some more; a thread beyond the pool only starts while the page is idle). Qt writes fission359.js,
  # fission359.wasm, qtloader.js and its own fission359.html next to the program; our start
  # page (packaging/web/index.html: loading bar, checks for isolation and WebGL 2) goes there too.
  set_target_properties(fission359 PROPERTIES
    QT_WASM_PTHREAD_POOL_SIZE 8
    QT_WASM_MAXIMUM_MEMORY 4GB
    QT_WASM_INITIAL_MEMORY 256MB)
  # AP-6.7c: the browser's storage for settings and rescued work (IDBFS), and the helpers the
  # file chooser and the download in src/services/src/browser_files.cpp use.
  target_link_options(fission359 PRIVATE -sALLOW_MEMORY_GROWTH=1 -sPTHREAD_POOL_SIZE_STRICT=0
    -lidbfs.js "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=[$stringToNewUTF8,$UTF8ToString]")
  add_custom_command(TARGET fission359 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${FISSION_PACKAGING_DIR}/web/index.html" "$<TARGET_FILE_DIR:fission359>/index.html"
    VERBATIM)
elseif(APPLE)
  set(_info_plist "${CMAKE_CURRENT_BINARY_DIR}/Info.plist")
  configure_file("${FISSION_PACKAGING_DIR}/macos/Info.plist.in" "${_info_plist}" @ONLY)
  set(_icns "${CMAKE_CURRENT_BINARY_DIR}/${FISSION_APP_NAME}.icns")
  fission_make_icns("${_icns}")
  target_sources(fission359 PRIVATE "${_icns}")
  set_source_files_properties("${_icns}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(fission359 PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST "${_info_plist}"
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${FISSION_APP_ID}")
  # vcpkg bundles the platform plugin "cocoa" next to the executable and the loader then looks
  # only there. The offscreen plugin lets tests and CI run the app without a display.
  # The copy has to use the Qt libraries of the bundle, not the Qt installation (relocate.py).
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_custom_command(TARGET fission359 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_BUNDLE_CONTENT_DIR:fission359>/PlugIns/platforms"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platforms/libqoffscreen.dylib"
            "$<TARGET_BUNDLE_CONTENT_DIR:fission359>/PlugIns/platforms/"
    COMMAND "${Python3_EXECUTABLE}" "${FISSION_PACKAGING_DIR}/macos/relocate.py" --plugin
            "$<TARGET_BUNDLE_DIR:fission359>"
            "$<TARGET_BUNDLE_CONTENT_DIR:fission359>/PlugIns/platforms/libqoffscreen.dylib"
    VERBATIM)
  install(TARGETS fission359 BUNDLE DESTINATION .)
else()
  set_target_properties(fission359 PROPERTIES INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
  install(TARGETS fission359 RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

  set(_desktop "${CMAKE_CURRENT_BINARY_DIR}/${FISSION_APP_ID}.desktop")
  set(_metainfo "${CMAKE_CURRENT_BINARY_DIR}/${FISSION_APP_ID}.metainfo.xml")
  configure_file("${FISSION_PACKAGING_DIR}/linux/${FISSION_APP_ID}.desktop.in" "${_desktop}" @ONLY)
  configure_file("${FISSION_PACKAGING_DIR}/linux/${FISSION_APP_ID}.metainfo.xml.in"
                 "${_metainfo}" @ONLY)
  install(FILES "${_desktop}" DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
  install(FILES "${_metainfo}" DESTINATION "${CMAKE_INSTALL_DATADIR}/metainfo")
  install(FILES "${FISSION_PACKAGING_DIR}/linux/${FISSION_APP_ID}.xml"
          DESTINATION "${CMAKE_INSTALL_DATADIR}/mime/packages")
  install(FILES "${FISSION_PACKAGING_DIR}/icons/${FISSION_APP_ID}.svg"
          DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
  foreach(_size ${FISSION_ICON_SIZES})
    if(_size LESS_EQUAL 512)
      install(FILES "${FISSION_PACKAGING_DIR}/icons/png/icon-${_size}.png"
              DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${_size}x${_size}/apps"
              RENAME "${FISSION_APP_ID}.png")
    endif()
  endforeach()
endif()
