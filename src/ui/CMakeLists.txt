# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_ui
  SOURCES
    src/layer.cpp src/viewport_3d.cpp src/theme_tokens.cpp src/theme.cpp src/language.cpp src/platform_info.cpp src/numbers.cpp src/document_model.cpp src/shown_mesh.cpp src/shown_places.cpp src/selection_controller.cpp src/placement_controller.cpp src/document_model_parts.cpp src/part_controller.cpp src/kit_controller.cpp src/document_model_kits.cpp src/shape_previews.cpp src/handle_controller.cpp src/gizmo_controller.cpp src/rotate_controller.cpp src/scale_controller.cpp src/snap_session.cpp src/distance_controller.cpp src/align_controller.cpp src/file_controller.cpp src/clipboard_payload.cpp src/export_controller.cpp src/export_net.cpp src/slicer_controller.cpp src/import_controller.cpp src/measure_controller.cpp src/section_controller.cpp src/section_cap_worker.cpp src/preferences.cpp src/command_search.cpp src/sketch_controller.cpp src/sketch_region_worker.cpp src/print_check_controller.cpp src/orientation_controller.cpp src/share_controller.cpp src/kit_previews.cpp
    src/own_parts_controller.cpp
    src/start_controller.cpp include/fission/ui/start_controller.h
    src/document_model_cutter.cpp src/step_value_groups.cpp src/step_value_groups.h
    src/mission_context.cpp src/mission_controller.cpp include/fission/ui/mission_context.h include/fission/ui/mission_controller.h
    src/document_model_edits.cpp
    include/fission/ui/viewport_3d.h include/fission/ui/theme.h include/fission/ui/language.h
    include/fission/ui/platform_info.h
    include/fission/ui/app_info.h include/fission/ui/numbers.h include/fission/ui/app_options.h
    include/fission/ui/document_model.h
    include/fission/ui/selection_controller.h include/fission/ui/placement_controller.h include/fission/ui/part_controller.h include/fission/ui/kit_controller.h include/fission/ui/kit_previews.h include/fission/ui/shape_previews.h include/fission/ui/handle_controller.h include/fission/ui/gizmo_controller.h include/fission/ui/rotate_controller.h include/fission/ui/scale_controller.h include/fission/ui/snap_session.h include/fission/ui/distance_controller.h include/fission/ui/align_controller.h include/fission/ui/file_controller.h include/fission/ui/clipboard_payload.h include/fission/ui/export_controller.h include/fission/ui/export_net.h include/fission/ui/slicer_controller.h include/fission/ui/import_controller.h include/fission/ui/measure_controller.h include/fission/ui/section_controller.h include/fission/ui/section_cap_worker.h include/fission/ui/preferences.h include/fission/ui/command_search.h include/fission/ui/sketch_controller.h include/fission/ui/sketch_region_worker.h include/fission/ui/print_check_controller.h include/fission/ui/orientation_controller.h include/fission/ui/share_controller.h
    include/fission/ui/own_parts_controller.h
  PUBLIC fission_interaction fission_services fission_render Qt6::Quick
  PRIVATE fission_core fission_features fission_io fission_analysis Qt6::Qml Qt6::GuiPrivate)

# The parts of the library (AP-5.3), written by the hidden test "write the parts of the library".
file(GLOB _fission_part_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/parts/*.fissionpart")
if(_fission_part_files)
  qt_add_resources(fission_ui "parts"
    PREFIX "/fission/parts"
    BASE "${PROJECT_SOURCE_DIR}/resources/parts"
    FILES ${_fission_part_files})
endif()

# The motifs of the library (AP-5.9), written by scripts/tools/make_motifs.py.
file(GLOB _fission_motif_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/motifs/*/*.svg")
qt_add_resources(fission_ui "motifs"
  PREFIX "/fission/motifs"
  BASE "${PROJECT_SOURCE_DIR}/resources/motifs"
  FILES ${_fission_motif_files} "${PROJECT_SOURCE_DIR}/resources/motifs/index.json")

# The kits (AP-5.8, ADR-0018): plain files, described by resources/kits/schema.json.
file(GLOB _fission_kit_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/resources/kits/*.json")
list(FILTER _fission_kit_files EXCLUDE REGEX "/schema\\.json$")
if(_fission_kit_files)
  qt_add_resources(fission_ui "kits"
    PREFIX "/fission/kits"
    BASE "${PROJECT_SOURCE_DIR}/resources/kits"
    FILES ${_fission_kit_files})
endif()

# The start page (AP-5.4): its tiles, and the gallery with a folder for each example, written by the
# hidden test "write the examples of the gallery" and scripts/tools/make_gallery_pictures.py.
file(GLOB _fission_gallery_files CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/resources/inspiration/*/combination.json"
     "${PROJECT_SOURCE_DIR}/resources/inspiration/*/model.fission"
     "${PROJECT_SOURCE_DIR}/resources/inspiration/*/preview.png")
qt_add_resources(fission_ui "gallery"
  PREFIX "/fission/inspiration"
  BASE "${PROJECT_SOURCE_DIR}/resources/inspiration"
  FILES ${_fission_gallery_files} "${PROJECT_SOURCE_DIR}/resources/inspiration/index.json")
qt_add_resources(fission_ui "start"
  PREFIX "/fission/start"
  BASE "${PROJECT_SOURCE_DIR}/resources/start"
  FILES "${PROJECT_SOURCE_DIR}/resources/start/tiles.json")
