# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_analysis
  SOURCES src/layer.cpp src/material.cpp src/printcheck.cpp src/orientation.cpp src/vase_mode.cpp
  PUBLIC fission_core)
