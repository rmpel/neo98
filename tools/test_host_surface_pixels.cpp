// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_surface_pixels.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <vector>
static unsigned Pack(unsigned mask, unsigned value)
{
    if (!mask) return 0;
    unsigned shift = 0, bits = 0;
    while (!(mask & 1)) { ++shift; mask >>= 1; }
    while (mask & 1) { ++bits; mask >>= 1; }
    return (bits >= 8 ? value << (bits - 8) : (value * ((1u << bits) - 1) + 127) / 255) << shift;
}
static void Reference(const Gpu::Surface &s, const unsigned *source)
{
    const unsigned bytes = s.bit_count / 8;
    for (int y = 0; y < s.height; ++y)
        for (int x = 0; x < s.width; ++x) {
            unsigned p = source[y * s.width + x];
            if (!(bytes == 4 && s.r_mask == 0xff0000 && s.g_mask == 0xff00 && s.b_mask == 0xff))
                p = Pack(s.r_mask, (p >> 16) & 255) | Pack(s.g_mask, (p >> 8) & 255) |
                    Pack(s.b_mask, p & 255) | Pack(s.a_mask, p >> 24);
            for (unsigned b = 0; b < bytes; ++b) s.bits[y * s.pitch + x * bytes + b] = p >> (b * 8);
        }
}
int main()
{
    struct Format { unsigned bits, r, g, b, a; };
    const Format formats[] = {
        {8,0xe0,0x1c,3,0}, {16,0xf800,0x7e0,0x1f,0}, {16,0x7c00,0x3e0,0x1f,0x8000},
        {16,0xf00,0xf0,0xf,0xf000}, {24,0xff0000,0xff00,0xff,0}, {24,0xff,0xff00,0xff0000,0},
        {32,0xff0000,0xff00,0xff,0}, {32,0xff0000,0xff00,0xff,0xff000000},
        {32,0xff,0xff00,0xff0000,0xff000000}, {32,0x3ff00000,0xffc00,0x3ff,0xc0000000},
        {16,0,0,0,0}
    };
    // Every possible eight-bit value occurs in every channel; odd widths and
    // padded, unaligned rows catch overwrites outside the guest pixel bytes.
    const int width = 137, height = 9;
    std::vector<unsigned> input(width * height);
    for (unsigned n = 0; n < input.size(); ++n)
        input[n] = ((n & 255) << 24) | (((n * 73) & 255) << 16) | (((n * 59) & 255) << 8) | ((n * 13) & 255);
    for (const auto &f : formats) {
        Gpu::Surface s; s.width=width; s.height=height; s.pitch=width * (f.bits / 8) + 7;
        s.bit_count=f.bits; s.r_mask=f.r; s.g_mask=f.g; s.b_mask=f.b; s.a_mask=f.a;
        std::vector<unsigned char> got(s.pitch * height + 2, 0xa5), expected=got;
        s.bits=got.data()+1; HostSurfacePixels::FromBgra(s,input.data());
        s.bits=expected.data()+1; Reference(s,input.data()); assert(got==expected);
        const bool standard = f.bits==32 && f.r==0xff0000 && f.g==0xff00 && f.b==0xff;
        assert(HostSurfacePixels::Bgra32(s)==standard);
        if (standard)
        {
            std::vector<unsigned> uploaded(input.size()+2,0x11223344);
            HostSurfacePixels::UploadBgra32(s,uploaded.data()+1);
            assert(uploaded.front()==0x11223344 && uploaded.back()==0x11223344 && got==expected);
            for (size_t i=0; i<input.size(); ++i)
                assert(uploaded[i+1]==(input[i] | (f.a ? 0u : 0xff000000u)));
            s.color_key=true; assert(!HostSurfacePixels::Bgra32(s)); s.color_key=false;
            s.bump=true; assert(!HostSurfacePixels::Bgra32(s)); s.bump=false;
            s.indexed=true; assert(!HostSurfacePixels::Bgra32(s)); s.indexed=false;
            s.a_mask=0xc0000000; assert(!HostSurfacePixels::Bgra32(s)); s.a_mask=f.a;
            s.pitch=width*4-1; assert(!HostSurfacePixels::Bgra32(s));
        }
    }
    // The dither: over a 4x4 tile every flat colour averages to its own
    // eight-bit value within half a step of eight bits, where rounding is off
    // by up to half a step of five; black and white stay exact.
    for (const auto &f : {formats[1], formats[2]}) {
        Gpu::Surface d; d.width=4; d.height=4; d.pitch=8; d.bit_count=16;
        d.r_mask=f.r; d.g_mask=f.g; d.b_mask=f.b; d.a_mask=f.a;
        std::vector<unsigned char> px(32);
        d.bits=px.data();
        for (unsigned v = 0; v < 256; ++v) {
            std::vector<unsigned> flat(16, 0xff000000u | v << 16 | v << 8 | v);
            HostSurfacePixels::FromBgra(d, flat.data(), true);
            auto mean = [&](unsigned mask) {
                unsigned shift = 0, bits = 0, m = mask;
                while (!(m & 1)) { m >>= 1; ++shift; }
                while (m & 1) { m >>= 1; ++bits; }
                double sum = 0;
                for (int n = 0; n < 16; ++n)
                    sum += ((px[n * 2] | px[n * 2 + 1] << 8) >> shift & ((1u << bits) - 1)) * 255.0 / ((1u << bits) - 1);
                return sum / 16;
            };
            for (unsigned mask : {f.r, f.g, f.b}) {
                const double m = mean(mask);
                assert(m > v - 0.5 && m < v + 0.5);
                if (v == 0 || v == 255) assert(m == v);
            }
            if (f.a) for (int n = 0; n < 16; ++n) assert((px[n * 2 + 1] & 0x80) != 0);
        }
    }
    // A 16-bit picture comes back as it was from a dithered write back, and
    // the byte order of Vulkan gives the pixels that of Metal gives.
    for (const auto &f : {formats[1], formats[2]}) {
        Gpu::Surface d; d.width=256; d.height=256; d.pitch=512; d.bit_count=16;
        d.r_mask=f.r; d.g_mask=f.g; d.b_mask=f.b;
        std::vector<unsigned short> px(65536), other(65536);
        std::vector<unsigned> bgra(65536), rgba(65536);
        auto wide = [](unsigned v, unsigned mask) {
            const unsigned shift = __builtin_ctz(mask), top = mask >> shift;
            return (((v & mask) >> shift) * 255 + top / 2) / top;
        };
        for (unsigned v = 0; v < 65536; ++v) {
            const unsigned r = wide(v,f.r), g = wide(v,f.g), b = wide(v,f.b);
            bgra[v] = r << 16 | g << 8 | b;
        }
        d.bits=reinterpret_cast<unsigned char *>(px.data()); HostSurfacePixels::FromBgra(d,bgra.data(),true);
        for (unsigned v = 0; v < 65536; ++v) assert(px[v] == (v & (f.r | f.g | f.b)));
        for (unsigned v = 0; v < 65536; ++v) {
            const unsigned r = v & 255, g = v >> 8, b = (v * 17) & 255;
            bgra[v] = r << 16 | g << 8 | b; rgba[v] = b << 16 | g << 8 | r;
        }
        HostSurfacePixels::FromBgraDithered(d,bgra.data());
        d.bits=reinterpret_cast<unsigned char *>(other.data()); HostSurfacePixels::FromBgraDithered(d,rgba.data(),true);
        assert(px == other);
    }
    Gpu::Surface s; s.width=800; s.height=600; s.pitch=1600; s.bit_count=16;
    s.r_mask=0xf800; s.g_mask=0x7e0; s.b_mask=0x1f;
    input.resize(800*600,0x7f987654);
    std::vector<unsigned char> pixels(800*600*2); s.bits=pixels.data();
    const auto start=std::chrono::steady_clock::now();
    for(int n=0;n<30;++n) HostSurfacePixels::FromBgra(s,input.data());
    const double milliseconds=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/30;
    printf("HOST SURFACE PIXELS PASS: 11 formats, BGRA uploads, all channel values, row padding; RGB565 800x600 %.3f ms\n",milliseconds);
}
