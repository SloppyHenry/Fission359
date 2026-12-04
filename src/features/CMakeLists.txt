# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Feature types talk to the geometry kernel only through the GAL interface (GeometryKernel).
fission_add_library(fission_features
<<<<<<< HEAD
  SOURCES src/layer.cpp src/builtin.cpp src/box.cpp src/cylinder.cpp src/shapes.cpp src/text.cpp src/combine.cpp src/place.cpp src/pattern.cpp src/mirror.cpp src/split.cpp src/blend.cpp src/face_offset.cpp src/face_ops.cpp src/fit.cpp src/split_connectors.cpp src/shell_draft.cpp src/import.cpp src/sketch.cpp src/sketch_regions.cpp src/extrude.cpp src/hole_tables.cpp src/hole.cpp src/thread.cpp src/helper_plane.cpp src/revolve.cpp src/sweep.cpp src/sweep_paths.cpp src/loft.cpp src/loft_profiles.cpp
=======
  SOURCES src/layer.cpp src/builtin.cpp src/box.cpp src/cylinder.cpp src/shapes.cpp src/text.cpp src/combine.cpp src/place.cpp src/pattern.cpp src/mirror.cpp src/split.cpp src/blend.cpp src/face_offset.cpp src/face_ops.cpp src/fit.cpp src/shell_draft.cpp src/import.cpp src/sketch.cpp src/sketch_regions.cpp src/extrude.cpp src/hole_tables.cpp src/hole.cpp src/thread.cpp src/helper_plane.cpp src/helper_datum.cpp src/revolve.cpp src/sweep.cpp src/sweep_paths.cpp src/loft.cpp src/loft_profiles.cpp
>>>>>>> origin/main
  PUBLIC fission_core)
