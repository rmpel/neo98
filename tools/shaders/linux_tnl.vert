#version 450
// SPDX-License-Identifier: GPL-2.0-or-later
// The fixed vertex functions of Direct3D: what Fixed::Convert (vulkan_fixed.h)
// does on the processor, value by value. Both draw the passes of one scene, so
// a change belongs into both; tools/test_vulkan_tnl.cpp compares them.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal_in;
layout(location = 2) in vec4 color_in;
layout(location = 3) in vec4 secondary_in;
layout(location = 4) in vec4 coords[4];

struct Light {
    vec4 position;      // in the space of the eye; w: 1 point, 2 spot, 3 directional
    vec4 direction;     // the same space, length 1; w: range
    vec4 diffuse;
    vec4 ambient;
    vec4 specular;
    vec4 attenuation;   // three factors, then the falloff of a spot
    vec4 cone;          // cosines of the outer and the inner angle
};
layout(std140, set = 1, binding = 0) uniform Transform {
    mat4 world_view;
    mat4 normals;
    mat4 projection;
    mat4 textures[4];
    vec4 diffuse, ambient, specular, emissive;   // the material; emissive.w: its power
    vec4 global_ambient;
    vec4 fog;           // start, end, density
    vec4 viewport;      // width, height
    uvec4 flags;        // Flag bits, lights, colour sources, the mode of the vertex fog
    uvec4 stages;       // each: generated from, vertex coordinates << 8, their number << 12, matrix << 16
    Light lights[8];
} t;
const uint Lighting = 1u, ColorVertex = 2u, LocalViewer = 4u, Normalize = 8u, Specular = 16u, RangeFog = 32u,
           HasColor = 64u, HasSecondary = 128u, EyeDepth = 256u, HasNormal = 512u;

layout(location = 0) noperspective out vec4 diffuse;
layout(location = 1) noperspective out vec4 specular;
layout(location = 2) out vec4 texcoord[8];
layout(location = 10) out float depth;
layout(location = 11) out float eye_w;
out gl_PerVertex { invariant vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[6]; };

vec3 unit(vec3 v) { float n = length(v); return n > 0.0 ? v / n : v; }
// Anything to the power of zero is one, zero too, which pow leaves open.
float power(float x, float y) { return y == 0.0 ? 1.0 : x <= 0.0 ? 0.0 : pow(x, y); }
bool has(uint flag) { return (t.flags.x & flag) != 0u; }
vec4 source(uint shift, vec4 material, vec4 color, vec4 secondary) {
    uint from = has(ColorVertex) ? t.flags.z >> shift & 15u : 0u;
    return from == 1u && has(HasColor) ? color : from == 2u && has(HasSecondary) ? secondary : material;
}

void main() {
    vec4 color = has(HasColor) ? color_in.bgra : vec4(1);
    vec4 secondary = has(HasSecondary) ? secondary_in.bgra : vec4(0, 0, 0, 1);
    vec4 eye = t.world_view * vec4(position, 1);
    vec3 normal = has(HasNormal) ? (t.normals * vec4(normal_in, 0)).xyz : vec3(0);
    if (has(Normalize)) normal = unit(normal);
    diffuse = color;
    specular = secondary;
    if (has(Lighting)) {
        vec4 material = source(0u, t.diffuse, color, secondary);
        vec4 ambient = t.global_ambient, lit = vec4(0), shine = vec4(0);
        vec3 viewer = has(LocalViewer) ? unit(-eye.xyz) : vec3(0, 0, -1);
        for (uint i = 0u; i < min(t.flags.y, 8u); ++i) {
            vec3 to = -t.lights[i].direction.xyz;
            float strength = 1;
            if (t.lights[i].position.w != 3.0) {
                vec3 delta = t.lights[i].position.xyz - eye.xyz;
                float distance = length(delta), range = t.lights[i].direction.w;
                if (range > 0.0 && distance > range) continue;
                to = distance > 0.0 ? delta / distance : vec3(0, 0, -1);
                vec4 a = t.lights[i].attenuation;
                float weaker = a.x + a.y * distance + a.z * distance * distance;
                strength = weaker > 0.0 ? 1.0 / weaker : 1.0;
                if (t.lights[i].position.w == 2.0) {
                    float rho = dot(-to, t.lights[i].direction.xyz);
                    vec2 cone = t.lights[i].cone.xy;
                    if (rho <= cone.x) continue;
                    if (rho < cone.y) strength *= power((rho - cone.x) / max(cone.y - cone.x, 1e-6), a.w);
                }
            }
            float facing = max(dot(normal, to), 0.0);
            ambient += t.lights[i].ambient * strength;
            lit += t.lights[i].diffuse * (facing * strength);
            if (has(Specular) && facing > 0.0)
                shine += t.lights[i].specular *
                         (power(max(dot(normal, unit(to + viewer)), 0.0), t.emissive.w) * strength);
        }
        diffuse = clamp(source(12u, vec4(t.emissive.rgb, 0), color, secondary) +
                        ambient * source(4u, t.ambient, color, secondary) + lit * material, 0.0, 1.0);
        diffuse.a = clamp(material.a, 0.0, 1.0);
        specular = clamp(shine * source(8u, t.specular, color, secondary), 0.0, 1.0);
        specular.a = 1;
    }
    if (t.flags.w != 0u) {
        float far = has(RangeFog) ? length(eye.xyz) : abs(eye.z);
        specular.a = clamp(t.flags.w == 3u ? (t.fog.y - far) / max(t.fog.y - t.fog.x, 1e-6)
                           : t.flags.w == 1u ? exp(-t.fog.z * far)
                                             : exp(-t.fog.z * t.fog.z * far * far), 0.0, 1.0);
    }
    vec4 clip = t.projection * eye;
    depth = has(EyeDepth) ? eye.z : clip.w != 0.0 ? clip.z / clip.w : 0.0;
    eye_w = clip.w;
    gl_Position = vec4(clip.x + clip.w / t.viewport.x, -clip.y + clip.w / t.viewport.y, clip.zw);
    gl_PointSize = 1;
    for (int i = 0; i < 8; ++i) texcoord[i] = vec4(0, 0, 1, 0);
    for (int i = 0; i < 4; ++i) {
        uint s = t.stages[i], from = s & 255u, carried = s >> 12 & 7u;
        if (from == 1u) texcoord[i] = vec4(normal, 1);
        else if (from == 2u) texcoord[i] = vec4(eye.xyz, 1);
        else if (from == 3u) {
            vec3 e = unit(eye.xyz);
            texcoord[i] = vec4(e - 2.0 * dot(e, normal) * normal, 1);
        } else if (carried != 0u) {
            // The value after the last one a vertex carries counts as one.
            vec4 c = coords[s >> 8 & 3u];
            texcoord[i] = carried == 1u ? vec4(c.x, 1, 0, 0) : carried == 2u ? vec4(c.xy, 1, 0)
                        : carried == 3u ? vec4(c.xyz, 1) : c;
        }
        if ((s & 65536u) != 0u) texcoord[i] = t.textures[i] * texcoord[i];
    }
    for (int i = 0; i < 6; ++i) gl_ClipDistance[i] = 1;
}
