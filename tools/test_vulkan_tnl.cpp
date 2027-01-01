// SPDX-License-Identifier: GPL-2.0-or-later
// Draws random scenes with the fixed vertex functions of Direct3D and writes
// the pictures; or compares two such files. test_vulkan_tnl.py runs it with
// the processor and with the GPU doing the transformation.
#include "../src/gpu_backend.h"
#include "host_vulkan.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
namespace
{
constexpr int Size = 96;
constexpr unsigned Scenes = 500;
std::mt19937 generator;
float Number(float low, float high) { return low + (high - low) * float(generator() >> 8) / float(1u << 24); }
unsigned Pick(unsigned count) { return generator() % count; }
bool Chance(unsigned one_in) { return !Pick(one_in); }
unsigned Bits(float value) { unsigned bits; memcpy(&bits, &value, 4); return bits; }
void Identity(float *m) { for (unsigned i = 0; i < 16; ++i) m[i] = i % 5 ? 0.0f : 1.0f; }
void Turn(float *m, bool uneven)
{
    const float a = Number(-3, 3), b = Number(-3, 3), x = uneven ? Number(.4f, 1.6f) : 1, y = uneven ? Number(.4f, 1.6f) : 1;
    const float r[16] = {std::cos(a) * x, std::sin(a) * std::cos(b) * x, std::sin(a) * std::sin(b) * x, 0,
                         -std::sin(a) * y, std::cos(a) * std::cos(b) * y, std::cos(a) * std::sin(b) * y, 0,
                         0, -std::sin(b), std::cos(b), 0, Number(-.5f, .5f), Number(-.5f, .5f), Number(-.5f, .5f), 1};
    memcpy(m, r, sizeof r);
}
void Four(float *v, float low, float high) { for (unsigned i = 0; i < 4; ++i) v[i] = Number(low, high); }
struct Picture { unsigned pixels[Size * Size]; };

// A bent sheet of `side` x `side` vertices in a random format.
struct Sheet
{
    static constexpr unsigned Side = 9;
    unsigned fvf = 2;
    Gpu::VertexLayout layout;
    std::vector<unsigned char> bytes;
    std::vector<unsigned short> indices;
    explicit Sheet(unsigned gap)
    {
        if (!Chance(5)) fvf |= 0x10;
        if (Chance(2)) fvf |= 0x40;
        if (Chance(3)) fvf |= 0x80;
        const unsigned sets = Pick(5);
        fvf |= sets << 8;
        // D3DFVF_TEXTUREFORMAT: 0 stands for two coordinates, 1 three, 2 four, 3 one.
        for (unsigned i = 0; i < sets; ++i) fvf |= (Chance(2) ? 0 : Pick(4)) << (16 + i * 2);
        layout = Gpu::VertexLayout::Of(fvf);
        bytes.resize(size_t(Side) * Side * gap * layout.stride);
        const float bend = Number(-1, 1);
        for (unsigned y = 0; y < Side; ++y)
            for (unsigned x = 0; x < Side; ++x)
            {
                auto *v = bytes.data() + size_t(y * Side + x) * gap * layout.stride;
                auto put = [&](int offset, std::initializer_list<float> values) {
                    for (float value : values) { memcpy(v + offset, &value, 4); offset += 4; }
                };
                const float u = x / float(Side - 1) * 2 - 1, w = y / float(Side - 1) * 2 - 1;
                put(0, {u, w, bend * (u * u - w * w) * .5f});
                if (layout.normal >= 0) put(layout.normal, {-bend * u, bend * w, Number(.7f, 1.3f)});
                for (int offset : {layout.diffuse, layout.specular})
                    if (offset >= 0) { const unsigned c = generator(); memcpy(v + offset, &c, 4); }
                for (unsigned i = 0; i < layout.texture_sets; ++i)
                    for (unsigned k = 0; k < layout.texture_size[i]; ++k)
                    {
                        const float value = k < 2 ? (k ? w : u) + Number(-.1f, .1f) : Number(.8f, 1.2f);
                        memcpy(v + layout.texture[i] + k * 4, &value, 4);
                    }
            }
        for (unsigned y = 0; y + 1 < Side; ++y)
            for (unsigned x = 0; x + 1 < Side; ++x)
                for (unsigned corner : {0u, 1u, Side, Side, 1u, Side + 1})
                    indices.push_back(static_cast<unsigned short>((y * Side + x + corner) * gap));
    }
};
void Scene(Gpu::Backend &gpu, unsigned number, Picture &out)
{
    generator.seed(number * 7919 + 1);
    Gpu::Surface surface, z, texture;
    surface.bits = reinterpret_cast<unsigned char *>(out.pixels);
    surface.width = surface.height = Size;
    surface.pitch = Size * 4;
    surface.bit_count = 32;
    surface.r_mask = 0xff0000; surface.g_mask = 0xff00; surface.b_mask = 0xff;
    static std::vector<unsigned> depth(Size * Size), texels(64);
    z = surface;
    z.bits = reinterpret_cast<unsigned char *>(depth.data());
    for (unsigned i = 0; i < 64; ++i) texels[i] = 0xff000000 | i * 0x040404 | (i & 8 ? 0x8000 : 0x80);
    texture = surface;
    texture.bits = reinterpret_cast<unsigned char *>(texels.data());
    texture.width = texture.height = 8;
    texture.pitch = 32;
    texture.owner = 1; texture.handle = 1; texture.generation = 1;
    surface.generation = z.generation = number + 1;

    Gpu::State state;
    auto *r = state.render;
    if (Chance(3)) { state.viewport_x = 10; state.viewport_y = 20; state.viewport_width = 70; state.viewport_height = 60; }
    else state.viewport_width = state.viewport_height = Size;
    Turn(state.world[0], Chance(2));
    Turn(state.view, false);
    state.view[14] = 3;
    Identity(state.projection);
    if (Chance(4)) { state.projection[0] = state.projection[5] = .6f; state.projection[10] = .15f; }
    else
    {
        state.projection[0] = state.projection[5] = 1.6f;
        state.projection[10] = 1.02f; state.projection[11] = 1; state.projection[14] = -.5f; state.projection[15] = 0;
    }
    r[7] = 1; r[14] = 1; r[23] = 4; r[22] = 1;
    r[137] = !Chance(4); r[141] = Pick(2); r[142] = Pick(2); r[143] = Pick(2); r[29] = Pick(2); r[139] = generator() & 0x3f3f3f;
    for (unsigned i = 145; i <= 148; ++i) r[i] = Pick(3);
    if (Chance(2))
    {
        r[28] = 1; r[34] = 0xc08040; r[36] = Bits(1.5f); r[37] = Bits(Chance(8) ? 1.5f : 4.5f); r[38] = Bits(.4f);
        r[Chance(4) ? 35 : 140] = 1 + Pick(3);
        r[48] = Pick(2);
    }
    Four(state.material.diffuse, 0, 1); Four(state.material.ambient, 0, 1);
    Four(state.material.specular, 0, 1); Four(state.material.emissive, 0, .3f);
    state.material.power = Chance(3) ? 0 : Number(1, 30);
    for (unsigned i = 0, count = Pick(9); i < count; ++i)
    {
        auto &l = state.lights[i * 3];
        l.enabled = true;
        l.type = 1 + Pick(3);
        Four(l.diffuse, 0, 1); Four(l.ambient, 0, .2f); Four(l.specular, 0, 1);
        for (auto *v : {l.position, l.direction}) for (unsigned k = 0; k < 3; ++k) v[k] = Number(-2, 2);
        l.range = Chance(4) ? 0 : Number(1, 6);
        l.attenuation[0] = Number(0, 1); l.attenuation[1] = Chance(2) ? 0 : Number(0, .5f); l.attenuation[2] = Chance(2) ? 0 : Number(0, .2f);
        l.theta = Number(.1f, 1); l.phi = l.theta + Number(0, 1.5f); l.falloff = Chance(3) ? 0 : Number(.5f, 3);
    }
    const unsigned gap = Chance(6) ? 5 : 1, stages = Pick(5);
    Sheet sheet(gap);
    for (unsigned i = 0; i < 8; ++i) { state.stage[i][1] = state.stage[i][4] = 1; Identity(state.texture[i]); }
    for (unsigned i = 0; i < stages; ++i)
    {
        auto *s = state.stage[i];
        s[1] = i ? 4 + Pick(5) : 4; s[4] = 4;            // modulate and more
        s[2] = 2; s[3] = i ? 1 : 0; s[5] = 2; s[6] = i ? 1 : 0;
        s[11] = Chance(3) ? (1 + Pick(3)) << 16 : Pick(4);
        s[16] = s[17] = 1 + Pick(2); s[18] = 1; s[12] = s[13] = s[14] = 1 + Pick(3);
        if (Chance(2))
        {
            s[24] = 2 + Pick(3);
            // Not v by itself: that is 1, the very edge of the texture.
            if (s[24] > 2 && Chance(2)) s[24] |= 256;
            for (unsigned k = 0; k < 16; ++k) state.texture[i][k] += Number(-.2f, .2f);
        }
    }
    if (!gpu.Begin(surface, &z)) { fputs("no batch\n", stderr); exit(1); }
    const int all[] = {0, 0, Size, Size};
    gpu.Clear(3, 0x203040, 1, 0, all, 1, state);
    for (unsigned i = 0; i < stages; ++i) gpu.SetTexture(i, &texture);
    Gpu::Draw draw;
    draw.fvf = sheet.fvf;
    draw.stride = sheet.layout.stride;
    draw.vertices = sheet.bytes.data();
    draw.vertex_count = Sheet::Side * Sheet::Side * gap;
    std::vector<unsigned char> unrolled;
    if (Chance(3))
    {
        // Without indices, not from the first vertex on.
        unrolled.assign(size_t(3) * draw.stride, 0);
        for (unsigned index : sheet.indices)
        {
            const auto *v = sheet.bytes.data() + size_t(index) * draw.stride;
            unrolled.insert(unrolled.end(), v, v + draw.stride);
        }
        draw.vertices = unrolled.data();
        draw.vertex_count = unsigned(sheet.indices.size()) + 3;
        draw.first_vertex = 3;
        draw.primitive = Gpu::TriangleList;
        draw.primitive_count = unsigned(sheet.indices.size()) / 3;
    }
    else
    {
        draw.primitive = Chance(6) ? Gpu::LineList : Gpu::TriangleList;
        draw.indices = sheet.indices.data();
        draw.index_count = unsigned(sheet.indices.size());
        if (Chance(3))
        {
            // The lower half, through a base vertex.
            draw.base_vertex = Sheet::Side * gap * 4;
            draw.index_count /= 2;
        }
    }
    gpu.Draw(draw, state);
    gpu.End();
    gpu.Sync(surface, false);
}
std::vector<Picture> Load(const char *path)
{
    std::vector<Picture> pictures(Scenes);
    FILE *file = fopen(path, "rb");
    if (!file || fread(pictures.data(), sizeof(Picture), Scenes, file) != Scenes) { fprintf(stderr, "cannot read %s\n", path); exit(1); }
    fclose(file);
    return pictures;
}
}
int main(int argc, char **argv)
{
    if (argc == 4 && !strncmp(argv[1], "--compare", 9))
    {
        // A renderer that runs on the processor (llvmpipe) rounds the coordinates
        // of a texture by the way a triangle came, which shows where they lie on
        // the edge of a texel, and a triangle that two edges of the view cut may
        // lose its colours there. No card does; a few scenes in a hundred do.
        const unsigned allowed = strcmp(argv[1], "--compare-software") ? 0 : Scenes / 20;
        const auto one = Load(argv[2]), other = Load(argv[3]);
        unsigned drawn = 0, bad = 0, worst = 0, most = 0;
        unsigned long long covered = 0, differ = 0;
        for (unsigned i = 0; i < Scenes; ++i)
        {
            unsigned part = 0, seen = 0, largest = 0;
            for (unsigned p = 0; p < Size * Size; ++p)
            {
                const unsigned a = one[i].pixels[p], b = other[i].pixels[p];
                seen += (a & 0xffffff) != 0x203040;
                unsigned distance = 0;
                for (unsigned shift : {0u, 8u, 16u})
                    distance = std::max(distance, unsigned(std::abs(int(a >> shift & 255) - int(b >> shift & 255))));
                largest = std::max(largest, distance);
                part += distance > 2;
            }
            drawn += seen > 100;
            covered += seen;
            differ += part;
            most = std::max(most, part);
            worst = std::max(worst, largest);
            // The edge of a triangle may fall on the other side of a pixel's middle.
            if (part > 8 + seen / 200) { ++bad; printf("scene %u: %u of %u pixels differ, by %u at most\n", i, part, seen, largest); }
        }
        printf("VULKAN TNL %u scenes, %u with a picture, %llu pixels, %llu differ, %u at most in one\n", Scenes, drawn, covered, differ, most);
        return bad > allowed || drawn < Scenes * 3 / 4;
    }
    if (argc != 2) return 2;
    auto *gpu = HostVulkan::Install();
    if (!gpu) return 77;
    puts(gpu->Name());
    std::vector<Picture> pictures(Scenes);
    for (unsigned i = 0; i < Scenes; ++i) Scene(*gpu, i, pictures[i]);
    FILE *file = fopen(argv[1], "wb");
    const bool written = file && fwrite(pictures.data(), sizeof(Picture), Scenes, file) == Scenes;
    return !(file && !fclose(file) && written);
}
