# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

# Core must not know Qt. Layer rules: cmake/FissionLayers.cmake.
fission_add_library(fission_core
  SOURCES src/layer.cpp src/version.cpp src/expression.cpp src/measures.cpp src/id.cpp
          src/sketch.cpp src/kaleidoscope.cpp src/sketch_solve.cpp src/loft_sections.cpp src/datum_ref.cpp src/docking.cpp src/part.cpp src/kit.cpp src/kit_apply.cpp src/kit_dice.cpp src/document.cpp src/feature_type.cpp src/generator.cpp src/recompute.cpp
          src/part_from_body.cpp
          src/commands.cpp src/history.cpp src/element_names.cpp src/selection.cpp src/scaling.cpp src/cuts.cpp src/shown_place.cpp src/body_looks.cpp src/resolve.cpp src/serialize.cpp
          src/condition.cpp src/mission.cpp
          src/body_edit.cpp
  PUBLIC fission_geometry nlohmann_json::nlohmann_json)

target_compile_definitions(fission_core PRIVATE FISSION_VERSION_STRING="${PROJECT_VERSION}")
