# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_io
  SOURCES src/layer.cpp src/fission_file.cpp src/part_file.cpp src/kit_file.cpp src/atomic_file.cpp src/export.cpp src/drawing.cpp src/svg_import.cpp src/svg_logo.cpp src/motif.cpp src/dxf_import.cpp src/trace.cpp src/mesh_import.cpp src/mesh_readers.cpp src/stl_import.cpp src/obj_import.cpp src/threemf_import.cpp src/gif.cpp src/scene_mesh.cpp src/glb_export.cpp src/usdz_export.cpp
  PUBLIC fission_core
  PRIVATE NanoSVG::nanosvg MINIZIP::minizip-ng nlohmann_json::nlohmann_json lib3mf::lib3mf)

target_include_directories(fission_io SYSTEM PRIVATE "${FISSION_LIB3MF_CPP_INCLUDE_DIR}")
