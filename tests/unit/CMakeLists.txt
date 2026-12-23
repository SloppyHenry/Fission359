# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# AP-6.7a: the tests split in two groups - the Qt-free core tests, which also build for
# WebAssembly and run under Node, and the tests of the app layers (desktop only).
set(_core_tests
  core/test_version.cpp
  core/test_expression.cpp
  core/test_condition.cpp
  core/test_mission.cpp
  core/test_measure_names.cpp
  core/test_variants.cpp
  core/test_measures.cpp
  core/test_document.cpp
  core/test_move_feature.cpp
  core/test_recompute.cpp
  core/test_history.cpp
  core/test_sketch.cpp
  core/test_kaleidoscope.cpp
  core/test_sketch_solve.cpp
  core/test_selection.cpp
  core/test_scaling.cpp
  core/test_cuts.cpp
  core/test_serialize.cpp
  core/test_groups.cpp
  core/test_body_looks.cpp
  core/test_resolve.cpp
  geometry/test_mesh_kernel.cpp
  geometry/test_deform.cpp
  geometry/test_low_poly.cpp
  geometry/test_field.cpp
  geometry/test_melt.cpp
  geometry/test_export_accuracy.cpp
  geometry/test_mesh_file.cpp
  geometry/test_mesh_healing.cpp
  naming/test_refs.cpp
  naming/test_scenarios.cpp
  naming/test_blend_scenarios.cpp
  naming/test_random.cpp
  naming/test_sensitivity.cpp
  features/test_primitives.cpp
  features/test_hole_tables.cpp
  features/test_combine.cpp
  features/test_split.cpp
  features/test_blend.cpp
  features/test_push_face.cpp
  features/test_face_ops.cpp
  features/test_fit_step.cpp
  features/test_split_connectors.cpp
  io/test_fit_example.cpp
  features/test_pattern_step.cpp
  features/test_mirror_step.cpp
  features/test_kaleidoscope_step.cpp
  features/test_kaleidoscope_regions.cpp
  features/test_helper_plane.cpp
  features/test_helper_plane_use.cpp
  features/test_hole_step.cpp
  features/test_thread_step.cpp
  features/test_face_decor.cpp
  features/test_shell_draft.cpp
  features/test_text_feature.cpp
  features/test_import.cpp
  features/test_import_mesh.cpp
  features/test_free_combine.cpp
  features/test_heightmap.cpp
  features/test_deform_step.cpp
  features/test_texture_step.cpp
  features/test_emboss_step.cpp
  features/test_emboss_curved.cpp
  features/test_motif_step.cpp
  features/test_smooth_combine.cpp
  features/test_dock.cpp
  features/test_insert_part.cpp
  features/test_part_from_body.cpp
  features/test_kits.cpp features/test_kit_dice.cpp
  features/test_sketch_feature.cpp
  features/test_extrude_feature.cpp
  features/test_revolve_feature.cpp
  features/test_sweep_feature.cpp
  features/test_sweep_paths.cpp
  features/test_loft_feature.cpp
  features/test_sketch_edges.cpp
  io/test_fission_file.cpp
  io/test_part_file.cpp
  io/test_kit_file.cpp
  io/test_library_parts.cpp
  io/test_versions.cpp
  io/test_print_parts.cpp
  io/test_export.cpp
  io/test_formats.cpp
  io/test_svg_import.cpp
  io/test_svg_logo.cpp
  io/test_motif.cpp
  io/test_library_motifs.cpp
  geometry/test_relief.cpp
  geometry/test_library_reliefs.cpp
  io/test_dxf_import.cpp
  io/test_trace.cpp
  io/test_mesh_import.cpp
  io/test_stl_catalogue.cpp
  io/test_gif.cpp
  io/test_scene_export.cpp
  geometry/test_occt_layer.cpp
  geometry/test_solids.cpp
  geometry/test_shapes.cpp
  geometry/test_hole_tool.cpp
  geometry/test_thread_tool.cpp
  geometry/test_rotation.cpp
  geometry/test_booleans_gal.cpp
  geometry/test_signatures.cpp
  geometry/test_blend_cases.cpp
  geometry/test_blends.cpp
  geometry/test_faces.cpp
  geometry/test_stretch.cpp
  geometry/test_transformed.cpp
  geometry/test_plausibility.cpp
  geometry/test_hollow.cpp
  geometry/test_draft.cpp
  geometry/test_seat.cpp
  geometry/test_text.cpp
  geometry/test_exchange.cpp
  geometry/test_measuring.cpp
  geometry/test_section.cpp
  geometry/test_sketch_curve.cpp
  geometry/test_sketch_intersections.cpp
  geometry/test_sketch_regions.cpp
  geometry/test_extrude.cpp
  geometry/test_revolve.cpp
  geometry/test_sweep.cpp
  geometry/test_loft.cpp
  geometry/test_pattern.cpp
  geometry/test_pattern2d.cpp
  geometry/test_surface_texture.cpp
  geometry/test_text_layout.cpp
  geometry/test_openings.cpp
  geometry/test_datum.cpp
  geometry/test_sketch_edge.cpp
  geometry/test_sketch_solver.cpp
  analysis/test_material.cpp
  analysis/test_printcheck.cpp
  analysis/test_vase_mode.cpp
  analysis/test_printcheck_catalog.cpp
  analysis/test_orientation.cpp
  core/test_generator.cpp
  features/generator_checks.cpp
  features/test_star_generator.cpp
  features/test_gear.cpp
  features/test_box_with_lid.cpp
  features/test_vase.cpp
  features/test_bauble.cpp
  features/test_snowflake.cpp
  features/test_cookie_cutter.cpp)

set(_app_tests
  services/test_settings.cpp
  services/test_printer_profiles.cpp
  services/test_kit_combinations.cpp
  services/test_platform.cpp
  services/test_browser_files.cpp
  services/test_slicers.cpp
  ui/test_motif_files.cpp
  ui/test_motif_ui.cpp
  ui/test_slicer_controller.cpp
  render/test_camera.cpp
  render/test_navigation.cpp
  render/test_picking.cpp
  render/test_pick.cpp
  render/test_scene_renderer.cpp
  render/test_detail.cpp
  ui/test_theme_tokens.cpp
  ui/test_numbers.cpp
  ui/test_document_model.cpp
  ui/test_value_names.cpp ui/test_cookie_cutter_ui.cpp
  ui/test_file_controller.cpp
  ui/test_preferences.cpp
  ui/test_mission_controller.cpp
  ui/test_command_search.cpp
  ui/test_export_controller.cpp
  ui/test_import_controller.cpp
  ui/test_import_meshes.cpp
  ui/test_free_output.cpp
  ui/test_measure_controller.cpp
  ui/test_section_controller.cpp
  ui/test_share_controller.cpp
  ui/test_print_check_controller.cpp
  ui/test_orientation_controller.cpp
  ui/test_measures_model.cpp
  ui/test_selection_controller.cpp
  ui/test_sketch_mode.cpp
  ui/test_sketch_tools.cpp
  ui/test_sketch_measures_ui.cpp
  ui/test_sketch_kaleidoscope_ui.cpp
  ui/test_sketch_takeover.cpp
  ui/test_sketch_regions_ui.cpp
  ui/test_placement.cpp
  ui/test_handles.cpp
  ui/test_shape_previews.cpp
  ui/test_make_parts.cpp ui/test_parts_ui.cpp
  ui/test_own_parts_ui.cpp ui/test_kits_ui.cpp ui/test_start_page.cpp
  ui/test_viewport_navigation.cpp
  ui/test_gizmo.cpp
  ui/test_rotate.cpp
  ui/test_shown_holes.cpp
  ui/test_scale.cpp
  ui/test_free_bodies.cpp
  ui/test_distances.cpp
  ui/test_body_edits.cpp
  ui/test_hole_edits.cpp
  ui/test_align.cpp
  ui/test_repair.cpp
  ui/test_messages.cpp
  ui/test_blend_edges.cpp
  ui/test_push_face_ui.cpp
  ui/test_pattern_ui.cpp
  ui/test_kaleidoscope_ui.cpp
  ui/test_face_decor_ui.cpp
  ui/test_deform_ui.cpp
  ui/test_melt_ui.cpp
  ui/test_mirror_ui.cpp
  interaction/test_drag.cpp
  interaction/test_snap.cpp
  interaction/test_distances.cpp
  interaction/test_align.cpp
  interaction/test_sketch_snap.cpp
  interaction/test_sketch_shapes.cpp
  interaction/test_sketch_tool.cpp
  interaction/test_sketch_edit.cpp
  interaction/test_sketch_offset.cpp
  interaction/test_sketch_pattern.cpp
  features/test_sketch_regions_features.cpp)

if(NOT FISSION_WEB_CORE)
  add_executable(fission_unit_tests ${_core_tests} ${_app_tests})
  target_link_libraries(fission_unit_tests PRIVATE
    fission_core fission_services fission_io fission_analysis lib3mf::lib3mf fission_features fission_geometry_occt fission_geometry_mesh fission_geometry_sketch fission_render fission_interaction fission_ui Catch2::Catch2WithMain)
else()
  # Web core: only the Qt-free libraries, the tests run as WebAssembly under Node.
  add_executable(fission_unit_tests ${_core_tests})
  target_link_libraries(fission_unit_tests PRIVATE
    fission_core fission_io fission_analysis lib3mf::lib3mf fission_features fission_geometry_occt fission_geometry_mesh fission_geometry_sketch Catch2::Catch2WithMain)
endif()
fission_apply_compiler_options(fission_unit_tests)
fission_web_test_options(fission_unit_tests)

target_include_directories(fission_unit_tests SYSTEM PRIVATE "${FISSION_LIB3MF_CPP_INCLUDE_DIR}")

target_compile_definitions(fission_unit_tests PRIVATE
  FISSION_TEST_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures"
  FISSION_PARTS_DIR="${CMAKE_SOURCE_DIR}/resources/parts"
  FISSION_MOTIFS_DIR="${CMAKE_SOURCE_DIR}/resources/motifs"
  FISSION_APP_QML_DIR="${CMAKE_SOURCE_DIR}/apps/fission359/qml"
  FISSION_APP_MISSIONS_DIR="${CMAKE_SOURCE_DIR}/apps/fission359/resources/missions"
  FISSION_INSPIRATION_DIR="${CMAKE_SOURCE_DIR}/resources/inspiration"
  FISSION_KITS_DIR="${CMAKE_SOURCE_DIR}/resources/kits"
  FISSION_APP_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/apps/fission359/resources/examples"
  FISSION_APP_FONTS_DIR="${CMAKE_SOURCE_DIR}/apps/fission359/resources/fonts")

# Surface structures refine a mesh in rounds: a loop without an end is to fail soon (sanitizers
# are several times slower). The motifs of the library (AP-5.9) are gone through
# one by one. Every other test keeps the limit of ctest.
set(_fission_texture_timeout 60)
if(FISSION_SANITIZE OR FISSION_WEB_CORE)
  set(_fission_texture_timeout 300)
endif()
# Under AddressSanitizer, known leaks of third-party libraries are listed in tests/lsan.supp.
if(FISSION_SANITIZE MATCHES "address")
  catch_discover_tests(fission_unit_tests TEST_SPEC "~[texture]~[motifs]"
    PROPERTIES ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp"
    ${_fission_discovery})
  catch_discover_tests(fission_unit_tests TEST_SPEC "[texture]~[.],[motifs]"
    PROPERTIES ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_SOURCE_DIR}/tests/lsan.supp"
    TIMEOUT ${_fission_texture_timeout}
    ${_fission_discovery})
else()
  catch_discover_tests(fission_unit_tests TEST_SPEC "~[texture]~[motifs]" ${_fission_discovery})
  catch_discover_tests(fission_unit_tests TEST_SPEC "[texture]~[.],[motifs]"
    PROPERTIES TIMEOUT ${_fission_texture_timeout} ${_fission_discovery})
endif()
