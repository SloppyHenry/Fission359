#version 440
// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// One triangle that covers the whole image; no vertex buffer.
layout(location = 0) out vec2 vUv;

layout(std140, binding = 0) uniform Params {
    mat4 mvp;
    mat4 lightVp;
    mat4 corr;
    vec4 eye;
    vec4 lightDir;
    vec4 bedColor;
    vec4 gridColor;
    vec4 gridMajor;
    vec4 bgCenter;
    vec4 bgEdge;
    vec4 shadowColor;
    vec4 params;
    vec4 bedSize;
    vec4 bodyOverride; // rgb, a = 1: draw every body in this colour
    vec4 view;       // x, y: size of the image in pixels, z: 1 if ambient occlusion is on
    vec4 clip;       // xyz: normal of the cut plane, w: offset; what lies beyond (dot(n, p) > w) is cut away. All 0: off
    vec4 glow;       // held against the light, see body.frag
    vec4 look;       // xyz: the way the camera looks
} u;

out gl_PerVertex {
    vec4 gl_Position;
};

void main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    // vUv: (0, 0) top left, (1, 1) bottom right, independent of the graphics API
    vUv = vec2(p.x, 1.0 - p.y);
    gl_Position = u.corr * vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
