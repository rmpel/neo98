// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Windows NT keeps most sections of WIN.INI, SYSTEM.INI, CONTROL.INI and others
// in the registry. ...\CurrentVersion\IniFileMapping has a value (or a key) per
// file, section and name that says where: USR: is HKEY_CURRENT_USER, SYS: is
// HKEY_LOCAL_MACHINE\Software, and in front of it ! writes the file as well,
// # and @ say how the registry is filled from it the first time.
#include "registry.h"
#include "windows_version.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace NtIniMapping
{
using Registry::U;
struct Place
{
    U root = Registry::Missing;
    char path[400] = {};
    bool file = false; // written to the file too
    explicit operator bool() const { return root != Registry::Missing; }
};
inline bool Text(Registry::Store &store, U key, const char *name, char (&out)[400])
{
    const Registry::Value *value = nullptr;
    if (store.Query(key, name, value) || !value || value->type != 1 || !value->data || value->size < 2 || value->size > sizeof out)
        return false;
    memcpy(out, value->data, value->size);
    out[value->size - 1] = 0;
    return out[0] != 0;
}
// Where the names of `section` are, or the one called `name`.
inline Place Find(const char *filename, const char *section, const char *name)
{
    Place place;
    if (!WindowsVersion::Nt || !section || !*section || strlen(section) > 100)
        return place;
    if (!filename || !*filename)
        filename = "WIN.INI";
    const char *leaf = filename;
    for (const char *p = filename; *p; ++p)
        if (*p == '\\' || *p == '/' || *p == ':') leaf = p + 1;
    if (strlen(leaf) > 60 || strchr(section, '\\'))
        return place;
    auto &store = Registry::System();
    char path[300], text[400];
    U file = Registry::Missing, key = Registry::Missing;
    bool created = false, below = false;
    snprintf(path, sizeof path, "Software\\Microsoft\\Windows NT\\CurrentVersion\\IniFileMapping\\%s", leaf);
    if (store.Open(store.roots[2], path, false, file, created))
        return place;
    if (!store.Open(file, section, false, key, created))
    {
        if (!(name && *name && Text(store, key, name, text)) && !Text(store, key, "", text))
            return place;
    }
    else if (!Text(store, file, section, text))
    {
        if (!Text(store, file, "", text))
            return place;
        below = true; // the whole file: each section is a key of its own
    }
    const char *p = text;
    for (; *p == '!' || *p == '#' || *p == '@'; ++p)
        if (*p == '!') place.file = true;
    const bool user = !strncmp(p, "USR:", 4);
    if (!user && strncmp(p, "SYS:", 4))
        return place;
    place.root = store.roots[user ? 1 : 2];
    snprintf(place.path, sizeof place.path, "%s%s%s%s", user ? "" : "Software\\", p + 4, below ? "\\" : "", below ? section : "");
    return place;
}
inline bool Read(const char *filename, const char *section, const char *name, char *out, U capacity)
{
    const Place place = Find(filename, section, name);
    auto &store = Registry::System();
    U key = Registry::Missing;
    bool created = false;
    const Registry::Value *value = nullptr;
    if (!place || store.Open(place.root, place.path, false, key, created) || store.Query(key, name, value) || !value)
        return false;
    if (value->type == 4 && value->size == 4)
    {
        U number;
        memcpy(&number, value->data, 4);
        snprintf(out, capacity, "%u", number);
        return true;
    }
    if (value->type != 1 && value->type != 2)
        return false;
    snprintf(out, capacity, "%.*s", int(value->size), value->size ? reinterpret_cast<const char *>(value->data) : "");
    return true;
}
// The names (or name=value) of a mapped section, each ending in a zero, and one more at the end.
inline U Section(const char *filename, const char *section, bool values, char *out, U capacity)
{
    const Place place = Find(filename, section, nullptr);
    auto &store = Registry::System();
    U key = Registry::Missing, used = 0;
    bool created = false;
    if (!place || capacity < 2 || store.Open(place.root, place.path, false, key, created))
        return 0;
    const Registry::Value *value = nullptr;
    for (U i = 0; !store.EnumValue(key, i, value); ++i)
    {
        if (!value || !value->name || !*value->name || (value->type != 1 && value->type != 2)) continue;
        const int text = value->size ? int(strnlen(reinterpret_cast<const char *>(value->data), value->size)) : 0;
        const U need = U(strlen(value->name)) + (values ? 1 + text : 0) + 1;
        if (used + need + 1 > capacity) break;
        used += values ? U(snprintf(out + used, capacity - used, "%s=%.*s", value->name, text, reinterpret_cast<const char *>(value->data)))
                       : U(snprintf(out + used, capacity - used, "%s", value->name));
        out[used++] = 0;
    }
    out[used] = 0;
    return used;
}
// Writes a name (value null: removes it; name null: empties the section).
inline bool Write(const char *filename, const char *section, const char *name, const char *value, bool &file)
{
    const Place place = Find(filename, section, name);
    file = !place || place.file;
    if (!place) return false;
    auto &store = Registry::System();
    U key = Registry::Missing;
    bool created = false;
    if (store.Open(place.root, place.path, true, key, created))
        return false;
    if (!name)
    {
        const Registry::Value *first = nullptr;
        for (U i = 0; !store.EnumValue(key, i, first) && first;)
        {
            char gone[260];
            snprintf(gone, sizeof gone, "%s", first->name ? first->name : "");
            if (store.DeleteValue(key, gone)) ++i;
        }
        return true;
    }
    if (!value) { store.DeleteValue(key, name); return true; }
    return !store.Set(key, name, 1, value, U(strlen(value) + 1));
}
}
