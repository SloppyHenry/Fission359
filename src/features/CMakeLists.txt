# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Feature types talk to the geometry kernel only through the GAL interface (GeometryKernel).
fission_add_library(fission_features
  SOURCES src/layer.cpp src/builtin.cpp src/box.cpp src/cylinder.cpp src/shapes.cpp src/text.cpp src/combine.cpp src/place.cpp src/dock.cpp src/pattern.cpp src/mirror.cpp src/kaleidoscope.cpp src/split.cpp src/print_cuts.cpp src/blend.cpp src/face_offset.cpp src/face_ops.cpp src/fit.cpp src/texture.cpp src/split_connectors.cpp src/shell_draft.cpp src/import.cpp src/sketch.cpp src/sketch_regions.cpp src/extrude.cpp src/hole_tables.cpp src/hole.cpp src/thread.cpp src/face_decor.cpp src/helper_plane.cpp src/helper_datum.cpp src/revolve.cpp src/sweep.cpp src/sweep_paths.cpp src/loft.cpp src/loft_profiles.cpp src/import_mesh.cpp src/heightmap.cpp src/picture_relief.cpp src/picture_file.cpp src/deform.cpp src/star_generator.cpp src/gear.cpp src/box_with_lid.cpp src/vase.cpp src/vessel_outline.cpp src/bauble.cpp src/snowflake.cpp src/cutter_outline.cpp src/cookie_cutter.cpp src/emboss.cpp src/smooth_combine.cpp src/surface_lettering.cpp src/surface_relief.cpp src/motif.cpp
  PUBLIC fission_core
  PRIVATE fission_io) # drawings kept in the project

# stb_image is a header without a target; only src/picture_file.cpp uses it.
target_include_directories(fission_features SYSTEM PRIVATE "${STB_INCLUDE_DIR}")
