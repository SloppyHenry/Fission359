# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_geometry_mesh
  SOURCES src/layer.cpp src/manifold_kernel.cpp
    include/fission/geo/mesh/manifold_kernel.h
  PUBLIC fission_geometry
  PRIVATE manifold::manifold)
