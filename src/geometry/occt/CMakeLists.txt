# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_geometry_occt
  SOURCES src/layer.cpp src/solids.cpp src/primitives.cpp src/profile_body.cpp src/cutter_body.cpp src/vessel_body.cpp src/turned_body.cpp src/booleans.cpp src/blends.cpp src/faces.cpp src/hole_tool.cpp src/thread_tool.cpp src/perforate.cpp src/knurl.cpp src/shell_edit.cpp src/stretch.cpp src/shell.cpp src/shell_prism.cpp src/draft.cpp src/signatures.cpp src/fonts.cpp src/text.cpp src/exchange.cpp src/measuring.cpp src/sketch_curve.cpp src/sketch_intersections.cpp src/sketch_regions.cpp src/extrude.cpp src/revolve.cpp src/sweep.cpp src/loft.cpp src/sketch_edge.cpp src/kernel.cpp src/section.cpp src/emboss.cpp src/emboss_letters.cpp src/emboss_round.cpp src/round_walls.cpp src/relief.cpp src/logo_ink.cpp
  PUBLIC fission_geometry
  PRIVATE ${FISSION_OCCT_TARGETS} TKService TKV3d # fonts and text outlines
          TKDESTEP TKDEIGES TKXCAF TKXSBase TKDE) # STEP / IGES with colours and names (AP-2.13)
