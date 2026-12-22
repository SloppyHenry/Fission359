# SPDX-FileCopyrightText: Fission359 contributors
# SPDX-License-Identifier: GPL-3.0-or-later

fission_add_library(fission_render
  SOURCES src/layer.cpp src/benchmark_scene.cpp src/scene.cpp src/detail.cpp src/camera.cpp src/navigation.cpp src/picking.cpp src/pick.cpp
          src/scene_renderer.cpp src/picture_renderer.cpp
  PUBLIC fission_core fission_geometry Qt6::Gui Qt6::GuiPrivate)

qt_add_shaders(fission_render "fission_render_shaders"
  # WebGL 2 in the browser reads GLSL ES 300 (AP-6.7b2); the others are the defaults.
  GLSL "100es,120,150,300es"
  PREFIX "/fission/render/shaders"
  BASE src/shaders
  FILES
    src/shaders/background.vert
    src/shaders/background.frag
    src/shaders/body.vert
    src/shaders/body.frag
    src/shaders/bed.frag
    src/shaders/flat.vert
    src/shaders/flat.frag
    src/shaders/cap.frag
    src/shaders/shadow.vert
    src/shaders/shadow.frag
    src/shaders/fullscreen.vert
    src/shaders/ssao.frag
    src/shaders/normal.frag
    src/shaders/exit.frag
    src/shaders/aoblur.frag
    src/shaders/pick.vert
    src/shaders/pickcorner.vert
    src/shaders/pick.frag
    src/shaders/overlay.vert
    src/shaders/overlay.frag)
