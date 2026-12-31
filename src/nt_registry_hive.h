// SPDX-License-Identifier: GPL-2.0-or-later
// The registry hive file of Windows NT, "regf" version 1.2 (NT 3.51), read into
// the store. Cells lie from 1000h, each behind its size; a key is "nk", a value
// "vk", a list of subkeys "lf", "li" or "ri". Names and texts become ANSI, the
// form of the store, in code page 1252.
// Every offset of the file is checked, so a damaged hive ends with an error.
#pragma once
#include <string.h>
namespace NtHive
{
using U = unsigned;
constexpr U None = ~0u, BadDatabase = 1009;
struct File
{
    const unsigned char *data;
    U size;
    bool old = false; // before version 1.2: a cell begins with one more dword
    U Word(U at) const { return at < size && size - at >= 2 ? data[at] | data[at + 1] << 8 : 0u; }
    U Long(U at) const { return Word(at) | Word(at + 2) << 16; }
    // Where the contents of a cell lie, or None unless `need` bytes are there.
    U Cell(U cell, U need) const
    {
        const U skip = old ? 8 : 4;
        if (cell >= size || size - cell < 0x1000 + skip) return None;
        const U at = cell + 0x1000 + skip;
        return size - at >= need ? at : None;
    }
};
inline char Ansi(U c)
{
    static const unsigned short high[32] = {0x20ac, 0, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160,
        0x2039, 0x152, 0, 0x17d, 0, 0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a,
        0x153, 0, 0x17e, 0x178};
    if (c < 0x80 || (c >= 0xa0 && c < 0x100)) return char(c);
    for (U i = 0; i < 32; ++i)
        if (high[i] == c) return char(0x80 + i);
    return '?';
}
// `Store` is Registry::Store; a template so that this file stays without it.
template <class Store> struct Reader
{
    File file;
    Store &store;
    U keys = 0, values = 0;
    U Values(U node, U count, U list)
    {
        if (!count) return 0;
        if (count > 0x10000) return BadDatabase;
        const U at = file.Cell(list, count * 4);
        if (at == None) return BadDatabase;
        for (U i = 0; i < count; ++i)
        {
            const U v = file.Cell(file.Long(at + i * 4), 20);
            if (v == None || file.Word(v) != 0x6b76) return BadDatabase;
            const U name_size = file.Word(v + 2), type = file.Long(v + 12);
            U size = file.Long(v + 4), data = v + 8;
            char name[512];
            if (name_size >= sizeof name || !Name(v + 20, name_size, file.Word(v + 16) & 1, name)) return BadDatabase;
            // Up to four bytes stand in place of the offset.
            if (size & 0x80000000u) { size &= 0x7fffffff; if (size > 4) return BadDatabase; }
            else if (size) { data = file.Cell(file.Long(v + 8), size); if (data == None) return BadDatabase; }
            const bool text = type == 1 || type == 2 || type == 7;
            unsigned char *bytes = new unsigned char[size + 2]();
            U length = size;
            if (text) { length = size / 2; for (U j = 0; j < length; ++j) bytes[j] = (unsigned char)Ansi(file.Word(data + j * 2)); }
            else memcpy(bytes, file.data + data, size);
            if (text && (!length || bytes[length - 1])) ++length;
            const U error = store.Set(node, name, type, bytes, length);
            delete[] bytes;
            if (error) return error;
            ++values;
        }
        return 0;
    }
    bool Name(U at, U bytes, bool narrow, char *out)
    {
        if (at > file.size || bytes > file.size - at) return false;
        const U n = narrow ? bytes : bytes / 2;
        for (U i = 0; i < n; ++i) out[i] = narrow ? char(file.data[at + i]) : Ansi(file.Word(at + i * 2));
        out[n] = 0;
        return true;
    }
    U List(U parent, U list, U depth, U nested = 0)
    {
        if (list == None) return 0;
        const U at = file.Cell(list, 4);
        if (at == None || nested > 2) return BadDatabase;
        const U kind = file.Word(at), count = file.Word(at + 2);
        const U step = kind == 0x666c || kind == 0x686c ? 8 : 4;
        if ((step == 4 && kind != 0x696c && kind != 0x6972) || file.Cell(list, 4 + count * step) == None) return BadDatabase;
        for (U i = 0; i < count; ++i)
        {
            const U child = file.Long(at + 4 + i * step);
            if (const U error = kind == 0x6972 ? List(parent, child, depth, nested + 1) : Key(parent, child, depth + 1)) return error;
        }
        return 0;
    }
    // A key below `parent`; the root of the hive (depth 0) is `parent` itself.
    U Key(U parent, U cell, U depth)
    {
        const U at = file.Cell(cell, 76);
        if (at == None || file.Word(at) != 0x6b6e || depth > 64 || ++keys > 0x40000) return BadDatabase;
        U node = parent;
        if (depth)
        {
            char name[512];
            const U n = file.Word(at + 72);
            if (!n || n >= sizeof name || !Name(at + 76, n, file.Word(at + 2) & 0x20, name)) return BadDatabase;
            if (depth == 1 && !strcmp(name, "ControlSet001")) strcpy(name, "CurrentControlSet");
            bool created = false;
            if (const U error = store.Open(parent, name, true, node, created)) return error;
        }
        if (const U error = Values(node, file.Long(at + 36), file.Long(at + 40))) return error;
        return file.Long(at + 20) ? List(node, file.Long(at + 28), depth) : 0;
    }
};
// Puts a whole hive below the key `node`. Zero or an error of Windows.
template <class Store> U Load(Store &store, U node, const unsigned char *data, U size, U &keys, U &values)
{
    File file{data, size};
    if (size < 0x1000 || memcmp(data, "regf", 4) || file.Long(20) != 1) return BadDatabase;
    file.old = file.Long(24) < 2;
    Reader<Store> reader{file, store};
    const U error = reader.Key(node, file.Long(36), 0);
    keys += reader.keys;
    values += reader.values;
    return error;
}
} // namespace NtHive
