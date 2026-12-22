#version 440
// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Depth only: the sides of a lithophane that look away from the viewer. The nearest of them is
// where the line of sight first leaves the material (AP-4.6c).
layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec4 vLight;
layout(location = 4) in vec4 vPattern;

layout(location = 0) out vec4 fragColor;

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

void main() {
    vec3 sight = u.glow.w > 0.5 ? u.look.xyz : vWorld - u.eye.xyz;
    if (dot(u.clip.xyz, vWorld) > u.clip.w || dot(vNormal, sight) <= 0.0) {
        discard;
    }
    fragColor = vec4(0.0);
}
