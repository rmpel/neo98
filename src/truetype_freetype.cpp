// SPDX-License-Identifier: GPL-2.0-or-later
// The font driver of truetype_machine.h on FreeType, for a Windows without the
// GDI32.DLL of Windows 98: the TrueType rasterizer of Windows NT 4.0 is in its
// kernel (WIN32K.SYS). The entries take and give what the driver of Windows 98
// does; tools/test_truetype_freetype.py compares the two over the same fonts.
// FreeType runs the instructions of a font as the rasterizers of the 1990s did
// (black and white, no subpixels).
#include "truetype_freetype.h"
#include "../third_party/freetype/include/ft2build.h"
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H
#include FT_TRUETYPE_TAGS_H
#include <map>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace TrueTypeFree
{
using namespace TrueTypeMachine;
namespace
{
constexpr U FileCapacity = 160, ContextCapacity = 8, Failed = ~0u;
// What a saved state keeps: which files are open and the contexts. FreeType's
// own objects are made again from the files when they are needed.
struct OpenedFile { char path[260]; U uses; };
struct Context { U file; int matrix[4]; };
struct State
{
    OpenedFile files[FileCapacity];
    Context contexts[ContextCapacity];
    bool started;
} state;
Reader reader;
Query query;
char failure[80];

struct Loaded
{
    char path[260];
    unsigned char *data;
    U size;
    FT_Face face;
    int x, y;       // the size set in the face, 26.6
};
struct Host
{
    FT_Library library = nullptr;
    std::map<U, Loaded> faces;
    // The scratch memory of Allocate. Nothing in it outlives a request.
    std::map<U, std::vector<unsigned char>> blocks;
    U next = 0x10000;
};
// A saved state does not have them: void, so that its table of types does not
// follow them into FreeType (src/state_rules/state.rules).
void *host_objects;
Host &host()
{
    if (!host_objects) host_objects = new Host;
    return *static_cast<Host *>(host_objects);
}

unsigned char *At(U address, U bytes)
{
    auto &blocks = host().blocks;
    auto it = blocks.upper_bound(address);
    if (it == blocks.begin()) return nullptr;
    --it;
    const U offset = address - it->first;
    return offset <= it->second.size() && bytes <= it->second.size() - offset ? it->second.data() + offset : nullptr;
}

Loaded *FaceOf(U file)
{
    if (!file || file > FileCapacity || !state.files[file - 1].uses) return nullptr;
    const char *path = state.files[file - 1].path;
    auto &h = host();
    auto it = h.faces.find(file);
    if (it != h.faces.end() && !strcmp(it->second.path, path)) return &it->second;
    if (it != h.faces.end())
    {
        FT_Done_Face(it->second.face);
        free(it->second.data);
        h.faces.erase(it);
    }
    Loaded l{};
    if (!h.library && FT_Init_FreeType(&h.library)) return nullptr;
    if (!reader || !reader(path, l.data, l.size) || !l.data) return nullptr;
    if (FT_New_Memory_Face(h.library, l.data, FT_Long(l.size), 0, &l.face) || !FT_IS_SFNT(l.face) ||
        !FT_IS_SCALABLE(l.face))
    {
        if (l.face) FT_Done_Face(l.face);
        free(l.data);
        return nullptr;
    }
    snprintf(l.path, sizeof l.path, "%s", path);
    return &(h.faces[file] = l);
}

U Open(U address)
{
    char path[260] = {};
    for (U i = 0; i + 1 < sizeof path; ++i)
    {
        const unsigned char *p = At(address + i, 1);
        if (!p || !*p) break;
        path[i] = char(*p);
    }
    for (U i = 0; i < FileCapacity; ++i)
        if (!state.files[i].uses)
        {
            state.files[i].uses = 1;
            memcpy(state.files[i].path, path, sizeof path);
            if (FaceOf(i + 1)) return i + 1;
            state.files[i] = {};
            break;
        }
    return 0;
}
void Close(U file)
{
    if (!file || file > FileCapacity) return;
    state.files[file - 1] = {};
    auto &h = host();
    if (auto it = h.faces.find(file); it != h.faces.end())
    {
        FT_Done_Face(it->second.face);
        free(it->second.data);
        h.faces.erase(it);
    }
}

// ---- tables of the file ---------------------------------------------------
struct Table
{
    const unsigned char *data = nullptr;
    U size = 0;
    U U16(U at) const { return at + 2 <= size ? U(data[at]) << 8 | data[at + 1] : 0; }
    int S16(U at) const { return short(U16(at)); }
    U U32(U at) const { return U16(at) << 16 | U16(at + 2); }
};
Table Find(const Loaded &l, const char *tag)
{
    const Table all{l.data, l.size};
    const U base = all.U32(0) == 0x74746366 ? all.U32(12) : 0;      // the first font of a collection
    for (U i = 0, n = all.U16(base + 4); i < n; ++i)
    {
        const U at = base + 12 + i * 16;
        if (at + 16 > l.size) break;
        if (memcmp(l.data + at, tag, 4)) continue;
        const U offset = all.U32(at + 8), size = all.U32(at + 12);
        if (offset < l.size) return {l.data + offset, size < l.size - offset ? size : l.size - offset};
    }
    return {};
}

void Put16(unsigned char *p, U at, U v) { p[at] = v & 255; p[at + 1] = v >> 8 & 255; }

// A name as UTF-16 in Intel byte order with its zero: English of the United
// States first, then any for Windows, then the Macintosh name.
std::vector<unsigned char> Name(const Loaded &l, U id)
{
    const Table t = Find(l, "name");
    const U strings = t.U16(4);
    U best = 0, at = 0, length = 0;
    for (U i = 0, n = t.U16(2); i < n; ++i)
    {
        const U r = 6 + i * 12, platform = t.U16(r), language = t.U16(r + 4);
        if (t.U16(r + 6) != id) continue;
        const U rank = platform == 3 ? (language == 0x409 ? 3 : 2) : platform == 1 ? 1 : 0;
        if (rank <= best) continue;
        best = rank;
        length = t.U16(r + 8);
        at = strings + t.U16(r + 10);
    }
    std::vector<unsigned char> out;
    if (best && at < t.size && length <= t.size - at)
        for (U i = 0; i < length; ++i)
            if (best == 1) { out.push_back(t.data[at + i]); out.push_back(0); }
            else if (i + 1 < length) { out.push_back(t.data[at + i + 1]); out.push_back(t.data[at + i]); ++i; }
    out.push_back(0);
    out.push_back(0);
    return out;
}

bool Symbol(const Loaded &l)
{
    for (int i = 0; i < l.face->num_charmaps; ++i)
        if (l.face->charmaps[i]->platform_id == 3 && l.face->charmaps[i]->encoding_id == 1) return false;
    for (int i = 0; i < l.face->num_charmaps; ++i)
        if (l.face->charmaps[i]->platform_id == 3 && l.face->charmaps[i]->encoding_id == 0) return true;
    return false;
}

// Entry 31: the metrics of the file in font units, then the names.
U Header(const Loaded &l, unsigned char *out, U size)
{
    const Table head = Find(l, "head"), hhea = Find(l, "hhea"), os2 = Find(l, "OS/2"), post = Find(l, "post"),
                maxp = Find(l, "maxp");
    unsigned char h[0x9a] = {};
    const U em = head.U16(18);
    Put16(h, 0, sizeof h);
    if (os2.size)
    {
        Put16(h, 0x02, os2.U16(74));
        Put16(h, 0x04, 0u - os2.U16(76));
        Put16(h, 0x06, os2.U16(4));
        Put16(h, 0x0a, os2.U16(2));
        Put16(h, 0x0c, os2.U16(64));
        Put16(h, 0x0e, os2.U16(66));
        if (os2.size >= 42) memcpy(h + 0x10, os2.data + 32, 10);
        Put16(h, 0x1a, os2.U16(62));
        Put16(h, 0x1c, os2.U16(8) | (post.U32(12) ? 1 : 0));
        Put16(h, 0x26, os2.U16(68));
        Put16(h, 0x28, os2.U16(70));
        Put16(h, 0x2a, os2.U16(72));
        for (U i = 0; i < 10; ++i) Put16(h, 0x40 + i * 2, os2.U16(10 + i * 2));
    }
    else
    {
        // A font of the Macintosh: what its other tables say.
        const U style = head.U16(44);
        Put16(h, 0x02, hhea.U16(4));
        Put16(h, 0x04, hhea.U16(6));
        Put16(h, 0x06, style & 1 ? 700 : 400);
        Put16(h, 0x0c, 0x20);
        Put16(h, 0x0e, 0xff);
        Put16(h, 0x1a, (style & 1 ? 0x20 : 0) | (style & 2 ? 1 : 0));
        Put16(h, 0x26, hhea.U16(4));
        Put16(h, 0x28, hhea.U16(6));
        Put16(h, 0x2a, hhea.U16(8));
    }
    Put16(h, 0x08, hhea.U16(10));
    Put16(h, 0x1e, hhea.U16(18));
    Put16(h, 0x20, hhea.U16(20));
    Put16(h, 0x22, U(int(post.U32(4)) * 10LL / 65536));      // tenths of a degree
    Put16(h, 0x24, em);
    Put16(h, 0x2c, em / 2);
    Put16(h, 0x2e, em / 4);
    Put16(h, 0x30, head.U16(36));
    Put16(h, 0x32, head.U16(42));
    Put16(h, 0x34, head.U16(40));
    Put16(h, 0x36, head.U16(38));
    Put16(h, 0x38, hhea.U16(4));
    Put16(h, 0x3a, hhea.U16(6));
    Put16(h, 0x3c, hhea.U16(8));
    Put16(h, 0x3e, head.U16(46));
    Put16(h, 0x54, post.U16(8));
    Put16(h, 0x56, post.U16(10));
    Put16(h, 0x58, maxp.U16(4));
    // The character sets of the code pages, the rest filled with 1.
    memset(h + 0x5a, 1, 16);
    if (Symbol(l)) h[0x5a] = 2;
    else
    {
        static const unsigned char sets[][2] = {{5, 0xb1}, {6, 0xb2}, {3, 0xa1}, {4, 0xa2}, {7, 0xba},
                                                {1, 0xee}, {2, 0xcc}, {17, 0x80}, {18, 0x86}, {19, 0x81}, {20, 0x88}};
        U n = 0x5a;
        const U pages = os2.U16(0) >= 1 ? os2.U32(78) : 1;
        h[n++] = 0;
        for (const auto &s : sets)
            if (pages >> s[0] & 1) h[n++] = s[1];
        h[n] = 0xff;
    }
    const std::vector<unsigned char> names[4] = {Name(l, 1), Name(l, 2), Name(l, 3), Name(l, 4)};
    static const unsigned char slots[4] = {0x8a, 0x92, 0x96, 0x8e};
    std::vector<unsigned char> all(h, h + sizeof h);
    for (U i = 0; i < 4; ++i)
    {
        Put16(all.data(), slots[i], U(all.size()));
        Put16(all.data(), slots[i] + 2, U(names[i].size()));
        all.insert(all.end(), names[i].begin(), names[i].end());
    }
    const U n = size < all.size() ? size : U(all.size());
    if (out) memcpy(out, all.data(), n);
    return out ? n : U(all.size());
}

// Entry 23: the VDMX table. A positive height gives the size whose cell has
// it, a negative one the ascent (high word) and descent of that size.
U Heights(const Loaded &l, U x, U y, int height)
{
    const Table t = Find(l, "VDMX");
    if (!t.size || !x || !y) return 0;
    const U groups = t.U16(4);
    for (U i = 0; i < groups; ++i)
    {
        const U r = 6 + i * 4;
        if (r + 4 > t.size) return 0;
        const U rx = t.data[r + 1], first = t.data[r + 2], last = t.data[r + 3];
        if (rx || first || last)
        {
            U a = x, b = y;
            while (b) { const U c = a % b; a = b; b = c; }
            if (rx != x / a || y / a < first || y / a > last) continue;
        }
        const U group = t.U16(6 + groups * 4 + i * 2), records = t.U16(group);
        for (U k = 0; k < records; ++k)
        {
            const U v = group + 4 + k * 6, size = t.U16(v);
            const int above = t.S16(v + 2), below = -t.S16(v + 4);
            if (height < 0 ? size == U(-height) : above + below == height)
                return height < 0 ? U(above) << 16 | (U(below) & 0xffff) : U(above) << 16 | size;
        }
        return 0;
    }
    return 0;
}

U IndexOf(const Loaded &l, U code)
{
    return U(FT_Get_Char_Index(l.face, code));
}
void SelectMap(const Loaded &l)
{
    static const int wanted[][2] = {{3, 1}, {3, 0}, {0, 3}, {0, 1}, {0, 0}, {1, 0}};
    for (const auto &w : wanted)
        for (int i = 0; i < l.face->num_charmaps; ++i)
            if (l.face->charmaps[i]->platform_id == w[0] && l.face->charmaps[i]->encoding_id == w[1])
            {
                FT_Set_Charmap(l.face, l.face->charmaps[i]);
                return;
            }
}
// Entry 30: the glyph of each code of a table, or of the codes from `base` on.
U Indices(const Loaded &l, U out, U bytes, U table, U base)
{
    const U count = bytes / 2;
    SelectMap(l);
    for (U i = 0; i < count; ++i)
    {
        U code = base + i;
        if (table)
        {
            const unsigned char *p = At(table + i * 2, 2);
            if (!p) return Failed;
            code = p[0] | U(p[1]) << 8;
        }
        const U index = code & 0xffff ? IndexOf(l, code & 0xffff) : 0;
        unsigned char *o = At(out + i * 2, 2);
        if (!o) return Failed;
        Put16(o, 0, index);
    }
    return count;
}

// The advance of a glyph in font units.
U Units(const Loaded &l, U index)
{
    const U full = Find(l, "hhea").U16(34);
    return full ? Find(l, "hmtx").U16((index < full ? index : full - 1) * 4) : 0;
}

// ---- glyphs -----------------------------------------------------------------
// The size the instructions run at and what is left of the matrix {a, b, c, d}
// of 16.16: x' = a x + c y, y' = b x + d y.
struct Scale { int x, y; bool plain, square; FT_Matrix rest; };
Scale Split(const int (&m)[4])
{
    auto big = [](int p, int q) { p = abs(p); q = abs(q); return p > q ? p : q; };
    Scale s{};
    int x = big(m[0], m[1]), y = big(m[2], m[3]);
    if (!m[1] && !m[2] && m[0] > 0 && m[3] > 0) s.plain = true;
    else if (!m[1] && m[0] > 0 && m[3] > 0) y = m[3];        // a slant leaves the lines of the height
    // Turned by whole quarters the lines stay lines. In any other direction the
    // fonts switch their instructions off (they ask with GETINFO).
    s.square = (!m[1] && !m[2]) || (!m[0] && !m[3]);
    if (x < 0x400) x = 0x400;
    if (y < 0x400) y = 0x400;
    s.x = x >> 10;
    s.y = y >> 10;
    s.rest.xx = FT_DivFix(m[0], x);
    s.rest.yx = FT_DivFix(m[1], x);
    s.rest.xy = FT_DivFix(m[2], y);
    s.rest.yy = FT_DivFix(m[3], y);
    return s;
}
bool Load(Loaded &l, const Context &c, U index, bool hinted, Scale &s)
{
    s = Split(c.matrix);
    if (l.x != s.x || l.y != s.y)
    {
        if (FT_Set_Char_Size(l.face, s.x, s.y, 72, 72)) return false;
        l.x = s.x;
        l.y = s.y;
    }
    return !FT_Load_Glyph(l.face, index, FT_LOAD_NO_BITMAP | (hinted && s.square ? FT_LOAD_TARGET_MONO : FT_LOAD_NO_HINTING));
}

// The advance in whole pixels, 26.6: what the font lists for the size ('hdmx'),
// the scaled width from the size on where the instructions no longer change it
// ('LTSH'), or what the instructions made of it.
int Advance(const Loaded &l, U index, const Scale &s)
{
    const int hinted = int(l.face->glyph->advance.x + 32) & ~63;
    if (!s.square || s.x & 63 || s.y & 63) return hinted;
    const U size = U(s.x) >> 6;
    if (s.x == s.y)
    {
        const Table t = Find(l, "hdmx");
        const U records = t.U16(2), length = t.U32(4);
        for (U i = 0; i < records && length; ++i)
        {
            const U at = 8 + i * length;
            if (at >= t.size || index + 2 >= length || at + 2 + index >= t.size) break;
            if (t.data[at] == size) return t.data[at + 2 + index] * 64;
        }
    }
    const Table t = Find(l, "LTSH");
    // The characters of a fixed-pitch font are all as wide.
    if ((index < t.U16(2) && 4 + index < t.size && size >= t.data[4 + index]) || Find(l, "post").U32(12))
        return int(FT_MulFix(FT_Long(Units(l, index)), l.face->size->metrics.x_scale) + 32) & ~63;
    return hinted;
}

void Put32(std::vector<unsigned char> &v, U x) { for (U i = 0; i < 4; ++i) v.push_back(x >> i * 8 & 255); }
void PutPoint(std::vector<unsigned char> &v, const FT_Vector &p) { Put32(v, U(p.x) << 10); Put32(v, U(p.y) << 10); }
// GGO_NATIVE: each contour from its first point on the curve, runs of lines
// and runs of quadratic splines.
std::vector<unsigned char> Native(const FT_Outline &o)
{
    std::vector<unsigned char> out;
    int start = 0;
    for (int c = 0; c < o.n_contours; ++c)
    {
        const int end = o.contours[c], n = end - start + 1;
        if (n < 2) { start = end + 1; continue; }
        auto on = [&](int i) { return (o.tags[start + i % n] & 1) != 0; };
        auto at = [&](int i) { return o.points[start + i % n]; };
        auto middle = [&](int i) { const FT_Vector p = at(i), q = at(i + 1);
                                   return FT_Vector{(p.x + q.x) / 2, (p.y + q.y) / 2}; };
        const size_t head = out.size();
        int first = 0;
        while (first < n && !on(first)) ++first;
        const bool none = first == n;       // no point on the curve at all
        if (none) first = 0;
        const FT_Vector begin = none ? middle(n - 1) : at(first);
        Put32(out, 0);
        Put32(out, 24);
        PutPoint(out, begin);
        int i = none ? 0 : first + 1;
        const int stop = none ? n : first + n;
        while (i < stop)
        {
            const size_t curve = out.size();
            const bool line = on(i);
            U points = 0;
            Put32(out, 0);
            if (line)
                for (; i < stop && on(i); ++i, ++points) PutPoint(out, at(i));
            else
            {
                for (; i < stop && !on(i); ++i, ++points) PutPoint(out, at(i));
                PutPoint(out, i < stop ? at(i) : begin);
                ++points;
                ++i;
            }
            out[curve] = line ? 1 : 2;
            out[curve + 2] = points & 255;
            out[curve + 3] = points >> 8 & 255;
        }
        const U bytes = U(out.size() - head);
        for (U k = 0; k < 4; ++k) out[head + k] = bytes >> k * 8 & 255;
        start = end + 1;
    }
    return out;
}

bool Raster(FT_Outline &o, int left, int bottom, int width, int height, std::vector<unsigned char> &bits, int &stride)
{
    stride = (width + 31) / 32 * 4;
    bits.assign(size_t(stride) * size_t(height), 0);
    FT_Bitmap b{};
    b.rows = unsigned(height);
    b.width = unsigned(width);
    b.pitch = stride;
    b.buffer = bits.data();
    b.pixel_mode = FT_PIXEL_MODE_MONO;
    b.num_grays = 2;
    FT_Outline_Translate(&o, -left * 64, -bottom * 64);
    const bool ok = !FT_Outline_Get_Bitmap(host().library, &o, &b);
    FT_Outline_Translate(&o, left * 64, bottom * 64);
    return ok;
}

int Turn(int v, FT_Fixed by) { return int(FT_MulFix(v, by)); }

// Entry 24. The metrics are six 32-bit values: the size of the box, then its
// origin and the advance in 16.16.
U GlyphOf(const Context &c, U flags, U metrics, U out, U size, U index)
{
    Loaded *l = FaceOf(c.file);
    if (!l || index >= U(l->face->num_glyphs)) return Failed;
    const U kind = flags & 7;
    Scale s;
    if (!Load(*l, c, index, !(flags & 0x1000), s)) return Failed;
    FT_Outline &o = l->face->glyph->outline;
    const int advance = Advance(*l, index, s);
    int cell[2] = {advance * 1024, 0};
    if (!s.plain)
    {
        FT_Outline_Transform(&o, &s.rest);
        cell[0] = Turn(advance * 1024, s.rest.xx);
        cell[1] = Turn(advance * 1024, s.rest.yx);
    }
    FT_BBox box{};
    if (o.n_points) FT_Outline_Get_CBox(&o, &box);
    // A pixel belongs to the glyph when its centre does.
    int left = int((box.xMin + 31) >> 6), right = int((box.xMax + 32) >> 6);
    int bottom = int((box.yMin + 31) >> 6), top = int((box.yMax + 32) >> 6);
    const bool empty = !o.n_points;
    if (empty) left = right = bottom = top = 0;
    else
    {
        if (right <= left) right = left + 1;
        if (top <= bottom) top = bottom + 1;
    }
    const int values[6] = {right - left, top - bottom, left * 65536, top * 65536, cell[0], cell[1]};
    if (metrics)
    {
        unsigned char *p = At(metrics, sizeof values);
        if (!p) return Failed;
        memcpy(p, values, sizeof values);
    }
    if (!kind || empty) return 0;
    std::vector<unsigned char> image;
    const int width = right - left, height = top - bottom;
    int stride = 0;
    if (kind == 2) image = Native(o);
    else if (kind == 1)
    {
        if (!Raster(o, left, bottom, width, height, image, stride)) return Failed;
    }
    else if (kind >= 4 && kind <= 6)
    {
        // The grey level of a pixel is the number of its 2, 4 or 8 by as many
        // parts that are black.
        const int part = kind == 4 ? 2 : kind == 5 ? 4 : 8;
        const FT_Matrix larger = {part * 0x10000, 0, 0, part * 0x10000};
        FT_Outline_Transform(&o, &larger);
        std::vector<unsigned char> fine;
        int fine_stride = 0;
        if (!Raster(o, left * part, bottom * part, width * part, height * part, fine, fine_stride)) return Failed;
        stride = (width + 3) & ~3;
        image.assign(size_t(stride) * size_t(height), 0);
        for (int y = 0; y < height * part; ++y)
            for (int x = 0; x < width * part; ++x)
                if (fine[size_t(y) * size_t(fine_stride) + size_t(x / 8)] & 0x80 >> (x & 7))
                    ++image[size_t(y / part) * size_t(stride) + size_t(x / part)];
    }
    else return Failed;
    if (out && size)
        if (unsigned char *p = At(out, 1))
        {
            const U n = size < image.size() ? size : U(image.size());
            if (n && At(out, n)) memcpy(p, image.data(), n);
        }
    return U(image.size());
}

// Entry 25: mode 4 the advances of all glyphs, mode 3 the kerning pairs of the
// characters of a table.
U WidthsOf(const Context &c, U mode, U out, U bytes, U table)
{
    Loaded *l = FaceOf(c.file);
    if (!l) return Failed;
    Scale s;
    if ((mode & 7) == 4)
    {
        const U count = bytes / 2 < U(l->face->num_glyphs) ? bytes / 2 : U(l->face->num_glyphs);
        for (U i = 0; i < count; ++i)
        {
            const bool ok = Load(*l, c, i, true, s);
            unsigned char *p = At(out + i * 2, 2);
            if (!p) return Failed;
            Put16(p, 0, ok ? U(Advance(*l, i, s)) >> 6 : 0);
        }
        return count;
    }
    if ((mode & 7) != 3) return Failed;
    const Table t = Find(*l, "kern");
    const U em = l->face->units_per_EM;
    if (!t.size || !em) return Failed;
    std::map<U, U> codes;           // a glyph is the last of its characters here
    SelectMap(*l);
    for (U i = 0; i < 256; ++i)
        if (const unsigned char *p = At(table + i * 2, 2))
            if (const U code = p[0] | U(p[1]) << 8)
                if (const U index = IndexOf(*l, code)) codes[index] = i;
    std::map<U, int> found;         // in the order of the characters
    U at = 4;
    for (U n = 0, tables = t.U16(2); n < tables; ++n)
    {
        const U length = t.U16(at + 2), coverage = t.U16(at + 4);
        if ((coverage & 0xff07) == 1)       // pairs, horizontal, not minimum
            for (U i = 0, pairs = t.U16(at + 6); i < pairs; ++i)
            {
                const U r = at + 14 + i * 6;
                if (r + 6 > t.size) break;
                const auto a = codes.find(t.U16(r)), b = codes.find(t.U16(r + 2));
                if (a == codes.end() || b == codes.end()) continue;
                const long long units = t.S16(r + 4) * (long long)(c.matrix[0]);
                found[a->second << 16 | b->second] =
                    int((units + (long long)em * 0x8000 * (units < 0 ? -1 : 1)) / ((long long)em * 65536));
            }
        at += length;
    }
    U count = 0;
    for (const auto &[pair, amount] : found)
    {
        if (unsigned char *p = (count + 1) * 6 <= bytes ? At(out + count * 6, 6) : nullptr)
        {
            Put16(p, 0, pair >> 16);
            Put16(p, 2, pair & 0xffff);
            Put16(p, 4, U(amount));
        }
        ++count;
    }
    return count;
}

// Entry 32: a table of the file, or the file. The answer is the bytes copied,
// or how many there are.
U Data(const Loaded &l, U tag, U offset, U out, U size)
{
    Table t{l.data, l.size};
    if (tag)
    {
        const char name[4] = {char(tag), char(tag >> 8), char(tag >> 16), char(tag >> 24)};
        t = Find(l, name);
        if (!t.data) return Failed;
    }
    if (!out || !size) return t.size;
    if (offset >= t.size) return Failed;
    const U n = size < t.size - offset ? size : t.size - offset;
    unsigned char *p = At(out, n);
    if (!p) return Failed;
    memcpy(p, t.data + offset, n);
    return n;
}
} // namespace

void SetReader(Reader r) { reader = r; }
void SetQuery(Query q) { query = q; }
bool Started() { return state.started; }
const char *Failure() { return failure; }
bool Start()
{
    auto &h = host();
    if (!h.library && FT_Init_FreeType(&h.library))
    {
        snprintf(failure, sizeof failure, "TrueType: FreeType did not start");
        return false;
    }
    return state.started = true;
}

U Call(U entry, const U *a, U count, bool &ok)
{
    ok = state.started;
    if (!ok) return 0;
    auto context = [&](U handle) -> Context * {
        return handle && handle <= ContextCapacity && state.contexts[handle - 1].file ? &state.contexts[handle - 1] : nullptr; };
    switch (entry)
    {
    case OpenFile: return Open(a[0]);
    case CloseFile: Close(a[0]); return 1;
    case FileHeader:
        if (const Loaded *l = FaceOf(a[0]))
            return Header(*l, a[2] ? At(a[2], a[3]) : nullptr, a[3]);
        return Failed;
    case Vdmx:
        if (const Loaded *l = FaceOf(a[0])) return Heights(*l, a[1], a[2], short(a[3]));
        return Failed;
    case GlyphIndices:
        if (const Loaded *l = FaceOf(a[0])) return Indices(*l, a[1], a[2], a[3], count > 4 ? a[4] : 0);
        return Failed;
    case FontData:
        if (const Loaded *l = FaceOf(a[0])) return Data(*l, a[1], a[2], a[3], a[4]);
        return Failed;
    case NewContext:
        if (FaceOf(a[0]))
            for (U i = 0; i < ContextCapacity; ++i)
                if (!state.contexts[i].file)
                {
                    state.contexts[i] = {a[0], {16 << 16, 0, 0, 16 << 16}};
                    return i + 1;
                }
        return 0;
    case FreeContext:
        if (auto *c = context(a[0])) *c = {};
        return 1;
    case SetTransform:
        if (auto *c = context(a[0]))
            if (const unsigned char *p = At(a[1], 0x1c))
            {
                memcpy(c->matrix, p + 12, sizeof c->matrix);
                return 0;
            }
        return Failed;
    case Glyph:
        if (const auto *c = context(a[0])) return GlyphOf(*c, a[1], a[2], a[3], a[4], a[5]);
        return Failed;
    case Widths:
        if (const auto *c = context(a[0])) return WidthsOf(*c, a[1], a[2], a[3], a[4]);
        return Failed;
    }
    ok = false;
    return 0;
}

U Allocate(U bytes)
{
    if (!state.started) return 0;
    auto &h = host();
    const U at = h.next;
    h.blocks[at].assign(bytes ? bytes : 1, 0);
    h.next += (bytes + 31) & ~15u;
    if (h.next > 0xf0000000u && h.blocks.size() == 1) h.next = 0x10000;
    return at;
}
void Release(U address)
{
    auto &h = host();
    h.blocks.erase(address);
    if (h.blocks.empty()) h.next = 0x10000;
}
bool Read(U address, void *out, U bytes)
{
    const unsigned char *p = At(address, bytes);
    if (p) memcpy(out, p, bytes);
    return p;
}
bool Write(U address, const void *in, U bytes)
{
    unsigned char *p = At(address, bytes);
    if (p) memcpy(p, in, bytes);
    return p;
}
U Read32(U address)
{
    U v = 0;
    Read(address, &v, 4);
    return v;
}
U String(const char *text)
{
    const U n = U(strlen(text)) + 1, at = Allocate(n);
    if (at) Write(at, text, n);
    return at;
}
} // namespace TrueTypeFree
