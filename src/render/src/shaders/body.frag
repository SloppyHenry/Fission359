#version 440
// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

layout(location = 0) in vec3 vNormal;
layout(location = 1) in vec4 vColor;
layout(location = 2) in vec3 vWorld;
layout(location = 3) in vec4 vLight;
layout(location = 4) in vec4 vPattern; // xyz: place on the body in mm, w: number of the material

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

layout(binding = 1) uniform sampler2D shadowMap;
layout(binding = 2) uniform sampler2D aoMap;
layout(binding = 3) uniform sampler2D exitMap; // depth where the line of sight leaves a lithophane

// Ambient occlusion at this pixel: 1 = open, smaller = in a corner. Same image orientation
// rule as the shadow map: y is flipped where textures run downwards.
float openness() {
    if (u.view.z < 0.5) {
        return 1.0;
    }
    vec2 ndc = vec2(2.0 * gl_FragCoord.x / u.view.x - 1.0,
                    u.params.x > 0.5 ? 1.0 - 2.0 * gl_FragCoord.y / u.view.y
                                     : 2.0 * gl_FragCoord.y / u.view.y - 1.0);
    vec2 uv = ndc * 0.5 + 0.5;
    if (u.params.x > 0.5) {
        uv.y = 1.0 - uv.y;
    }
    return texture(aoMap, uv).r;
}

// 1 = in the light, 0 = in the shadow; a soft edge from 3 x 3 samples.
float lightAmount(vec3 normal) {
    if (u.bedSize.z < 0.5) {
        return 1.0;
    }
    vec3 ndc = vLight.xyz / vLight.w;
    vec2 uv = ndc.xy * 0.5 + 0.5;
    if (u.params.x > 0.5) {
        uv.y = 1.0 - uv.y;
    }
    float depth = ndc.z * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || depth > 1.0) {
        return 1.0;
    }
    float bias = max(0.0015 * (1.0 - dot(normal, u.lightDir.xyz)), 0.0006);
    vec2 texel = vec2(u.params.y);
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float stored = texture(shadowMap, uv + vec2(x, y) * texel * 1.5).r;
            lit += (depth - bias <= stored) ? 1.0 : 0.0;
        }
    }
    return lit / 9.0;
}

// --- filaments (AP-5.5). The numbers are those of materialNumber() in scene_renderer.cpp:
// 0 matte PLA, 1 silk, 2 PETG, 3 clear, 4 marble, 5 wood, 6 clear on a solid body,
// 7 the colour of a heat map.

// Smooth noise from 0 to 1 without sin(): the same on every graphics card.
float hash(vec3 p) {
    p = fract(p * 0.3183099 + vec3(0.1, 0.17, 0.13));
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float noise(vec3 p) {
    vec3 cell = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash(cell), hash(cell + vec3(1, 0, 0)), f.x),
                   mix(hash(cell + vec3(0, 1, 0)), hash(cell + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(cell + vec3(0, 0, 1)), hash(cell + vec3(1, 0, 1)), f.x),
                   mix(hash(cell + vec3(0, 1, 1)), hash(cell + vec3(1, 1, 1)), f.x), f.y), f.z);
}

float cloud(vec3 p) {
    return 0.5 * noise(p) + 0.27 * noise(p * 2.1 + 5.3) + 0.15 * noise(p * 4.3 + 11.7)
         + 0.08 * noise(p * 8.7 + 23.1);
}

vec3 marble(vec3 base, vec3 p) {
    float bend = cloud(p * 0.09);
    float vein = abs(fract(p.x * 0.028 + p.y * 0.017 + p.z * 0.035 + 1.6 * bend) * 2.0 - 1.0);
    float strength = (1.0 - smoothstep(0.0, 0.22, vein)) * (0.45 + 0.55 * cloud(p * 0.21 + 3.0));
    strength += 0.18 * smoothstep(0.45, 0.75, cloud(p * 0.16 + 9.0));
    // Dark veins on a light stone, light ones on a dark stone.
    float light = dot(base, vec3(0.3, 0.59, 0.11));
    vec3 other = light > 0.4 ? base * 0.42 : mix(base, vec3(1.0), 0.5);
    return mix(base, other, clamp(strength, 0.0, 0.85));
}

vec3 wood(vec3 base, vec3 p) {
    // Year rings round an axis beside the body, a little oval and uneven, and fine fibres.
    vec2 fromHeart = (p.xy + vec2(9.0, 14.0)) * vec2(1.0, 0.45);
    float ring = fract(0.33 * (length(fromHeart) + 3.0 * cloud(vec3(p.xy * 0.06, p.z * 0.02))));
    float late = smoothstep(0.35, 0.9, ring) * (1.0 - smoothstep(0.93, 1.0, ring));
    float fibre = noise(vec3(p.xy * 3.5, p.z * 0.25));
    return base * (1.0 - 0.33 * late) * (0.9 + 0.16 * fibre);
}

// --- a lithophane held against the light (AP-4.6c) ---
// u.glow: x = 1 when it is on; y, z: the numbers of the projection that turn a depth into a
// distance along the view; w = 1 for a parallel projection.
float distanceOf(float depth) {
    float ndc = 2.0 * depth - 1.0;
    return u.glow.w > 0.5 ? (u.glow.z - ndc) / u.glow.y : u.glow.z / (ndc + u.glow.y);
}

// The part of the light behind the body that comes through here: 1.735 exp(-0.892 d) for white
// PLA, which is 85 % at 0.8 mm and 10 % at 3.2 mm. d is the material along the line of sight, up
// to where it first leaves the body.
float lightThrough() {
    vec2 uv = gl_FragCoord.xy / u.view.xy; // the depth image has the rows of this one
    float depth = texture(exitMap, uv).r;
    if (depth >= 1.0) {
        return 0.0; // the very rim: seen edge on
    }
    vec3 fromEye = vWorld - u.eye.xyz;
    float here = dot(fromEye, u.look.xyz);
    float slant = u.glow.w > 0.5 ? 1.0 : length(fromEye) / here;
    float thickness = max(distanceOf(depth) - here, 0.0) * slant;
    return min(1.734797 * exp(-0.891694 * thickness), 1.0);
}

void main() {
    if (dot(u.clip.xyz, vWorld) > u.clip.w) {
        discard;
    }
    vec3 viewDir = normalize(u.eye.xyz - vWorld);
    vec3 n = normalize(vNormal);
    bool seenFromBehind = dot(n, viewDir) < 0.0;
    if (seenFromBehind) {
        n = -n; // two-sided: a face is lit from the side the viewer sees
    }
    // 16 is added to the number of the material of a lithophane.
    bool lithophane = vPattern.w > 15.5;
    if (lithophane && u.glow.x > 0.5 && !seenFromBehind) {
        // Warm light in the tone of the filament, in the brightness of the screen (gamma 2.2).
        vec3 tone = vColor.rgb / max(max(vColor.r, max(vColor.g, vColor.b)), 0.01);
        vec3 through = lightThrough() * vec3(1.0, 0.94, 0.84);
        fragColor = vec4(pow(through, vec3(1.0 / 2.2)) * tone, 1.0);
        return;
    }
    if (int(vPattern.w + 0.5) == 7) {
        // The heat map of a check: the colour of the legend, with just enough shading to see the
        // shape. No shadows and no light of the room: they would look like another value.
        fragColor = vec4(vColor.rgb * (0.72 + 0.28 * max(dot(n, viewDir), 0.0)), 1.0);
        return;
    }
    float lit = lightAmount(n);
    float diffuse = max(dot(n, u.lightDir.xyz), 0.0) * lit;
    float fill = max(dot(n, viewDir), 0.0);
    float ambient = 0.46 + 0.14 * n.z;
    vec3 base = u.bodyOverride.a > 0.5 ? u.bodyOverride.rgb : vColor.rgb;
    // One neutral colour for all bodies also means no materials.
    int material = u.bodyOverride.a > 0.5 ? 0 : int(vPattern.w + 0.5) - (lithophane ? 16 : 0);
    if (material == 4) {
        base = marble(base, vPattern.xyz);
    } else if (material == 5) {
        base = wood(base, vPattern.xyz);
    }
    float open = material == 3 ? 1.0 : openness(); // the corners behind it are not its own
    vec3 c = base * (ambient * open + 0.5 * diffuse * mix(1.0, open, 0.5) + 0.1 * fill * open);
    if (seenFromBehind && dot(u.clip.xyz, u.clip.xyz) > 0.0) {
        c *= 0.8; // the inside of a cut body, seen through the cut, a little darker
    }
    float alpha = vColor.a;
    if (material == 1 || material == 2 || material == 3 || material == 6) {
        // Shiny filaments: the light and the bright room mirrored in the surface.
        vec3 halfway = normalize(u.lightDir.xyz + viewDir);
        float mirror = max(dot(n, halfway), 0.0) * step(0.0, dot(n, u.lightDir.xyz));
        float edge = pow(1.0 - fill, 3.0);
        float room = smoothstep(0.35, 1.0, reflect(-viewDir, n).z);
        if (material == 1) { // silk: a wide sheen in its own colour
            vec3 sheen = mix(base, vec3(1.0), 0.45);
            c = c * 0.88 + sheen * (0.6 * pow(mirror, 12.0) * lit + 0.26 * room + 0.2 * edge);
        } else { // PETG and clear: a small hard highlight
            float spot = 0.75 * pow(mirror, 90.0) * lit;
            float gloss = 0.1 * room + 0.12 * edge;
            c += vec3(spot + gloss);
            if (material == 3) {
                alpha = clamp(0.34 + 0.45 * edge + spot, 0.0, 0.95);
            }
        }
        c = min(c, vec3(1.0));
    }
    fragColor = vec4(c, alpha);
}
