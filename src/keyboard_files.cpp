// SPDX-License-Identifier: GPL-2.0-or-later
#include "keyboard_files.h"
#include "files.h"
#include "registry.h"
#include "win98_keyboard_file.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <stdlib.h>
#include <strings.h>
namespace KeyboardFiles
{
using Win98KeyboardTranslate::BuiltLayout;
using Win98KeyboardTranslate::Layout;
using Win98KeyboardTranslate::LayoutFile;
namespace
{
// The files read so far by their name; null for one that is missing or no
// layout. Of the process, not of the machine: a loaded state reads them
// again.
struct Store
{
    std::map<std::string, std::unique_ptr<LayoutFile>> files;
    // What FindLayout asked for, on every key.
    std::map<unsigned, const Layout *> handles;
};
Store &Known()
{
    static Store store;
    return store;
}

constexpr char Layouts[] = "System\\CurrentControlSet\\Control\\Keyboard Layouts";

std::string Text(const Registry::Value *value)
{
    if (!value || value->type != 1 || !value->data) return "";
    const auto *text = reinterpret_cast<const char *>(value->data);
    return std::string(text, strnlen(text, value->size));
}

std::string Upper(std::string text)
{
    for (auto &c : text)
        if (c >= 'a' && c <= 'z') c = char(c - 32);
    return text;
}

// A value of the key of one layout.
std::string Entry(unsigned number, const char *name)
{
    if (Registry::SystemInitializationError()) return "";
    auto &store = Registry::System();
    char path[sizeof Layouts + 10];
    snprintf(path, sizeof path, "%s\\%08X", Layouts, number);
    unsigned key = 0;
    bool created = false;
    const Registry::Value *value = nullptr;
    if (store.Open(store.roots[2], path, false, key, created) || store.Query(key, name, value)) return "";
    return Text(value);
}

bool ReadFile(const std::string &name, std::vector<unsigned char> &bytes)
{
    Files::Session session{Files::System()};
    unsigned handle = 0, status = 0, size = 0, done = 0;
    if (session.Open(("C:\\WINDOWS\\SYSTEM\\" + name).c_str(), 1, 1, 3, 0, handle, status)) return false;
    // The largest of Windows 98 has 1.5 KB.
    bool okay = !session.Size(handle, size) && size && size <= 65536;
    if (okay)
    {
        bytes.resize(size);
        okay = !session.Read(handle, bytes.data(), size, done) && done == size;
    }
    session.Close(handle);
    return okay;
}

// The language whose layout of the runtime itself is this file: the
// languages of Latin America share KBDLA.KBD, Catalan and Basque KBDSP.KBD.
unsigned Built(const std::string &file)
{
    static const struct { const char *file; unsigned language; } names[] = {
        {"KBDUS.KBD", 0x409}, {"KBDGR.KBD", 0x407}, {"KBDSP.KBD", 0x40a}, {"KBDLA.KBD", 0x80a},
        {"KBDNO.KBD", 0x414}, {"KBDFR.KBD", 0x40c}, {"KBDRU.KBD", 0x419}};
    for (const auto &name : names)
        if (file == name.file) return name.language;
    return 0;
}

const Layout *FromHandle(unsigned handle)
{
    auto &handles = Known().handles;
    if (const auto known = handles.find(handle); known != handles.end()) return known->second;
    const unsigned high = handle >> 16;
    return handles[handle] = Find(high < 0xf000 ? (high ? high : handle) : NumberOfVariant(high & 0xfff, handle & 0xffff));
}
} // namespace

void Install()
{
    Refresh();
    Win98KeyboardTranslate::LayoutFromFile = FromHandle;
}

void Refresh()
{
    Known().handles.clear();
    auto &files = Known().files;
    for (auto at = files.begin(); at != files.end();)
        if (at->second) ++at;
        else at = files.erase(at);
}

std::string FileName(unsigned number)
{
    const std::string name = Upper(Entry(number, "layout file"));
    // A name alone, in the folder of the system.
    return name.size() > 12 || name.find_first_of("\\/:") != std::string::npos ? "" : name;
}

const Layout *Find(unsigned number)
{
    if (const Layout *layout = BuiltLayout(number)) return layout;
    const std::string name = FileName(number);
    if (name.empty()) return nullptr;
    if (const unsigned language = Built(name)) return BuiltLayout(language);
    auto &files = Known().files;
    const auto known = files.find(name);
    if (known != files.end()) return known->second ? &known->second->layout : nullptr;
    auto &file = files[name];
    std::vector<unsigned char> bytes;
    if (ReadFile(name, bytes))
    {
        file = std::make_unique<LayoutFile>();
        if (!file->Read(std::move(bytes))) file.reset();
    }
    return file ? &file->layout : nullptr;
}

std::vector<unsigned> Numbers()
{
    std::vector<unsigned> numbers;
    if (Registry::SystemInitializationError()) return numbers;
    auto &store = Registry::System();
    unsigned key = 0, child = 0;
    bool created = false;
    if (store.Open(store.roots[2], Layouts, false, key, created)) return numbers;
    for (unsigned i = 0; !store.EnumKey(key, i, child); ++i)
    {
        const char *name = store.nodes[child].name;
        char *end = nullptr;
        const unsigned long number = name && strlen(name) == 8 ? strtoul(name, &end, 16) : 0;
        if (number && end && !*end && Find(unsigned(number))) numbers.push_back(unsigned(number));
    }
    return numbers;
}

unsigned Variant(unsigned number)
{
    return unsigned(strtoul(Entry(number, "layout id").c_str(), nullptr, 16)) & 0xfff;
}

unsigned NumberOfVariant(unsigned variant, unsigned language)
{
    if (Registry::SystemInitializationError()) return 0;
    auto &store = Registry::System();
    unsigned key = 0, child = 0, found = 0;
    bool created = false;
    if (!variant || store.Open(store.roots[2], Layouts, false, key, created)) return 0;
    for (unsigned i = 0; !store.EnumKey(key, i, child); ++i)
    {
        const char *name = store.nodes[child].name;
        const unsigned number = name ? unsigned(strtoul(name, nullptr, 16)) : 0;
        // Two layouts share a number in MULTILNG.INF (00010407 and 00040408
        // are both 11h); the one of the language comes first.
        if (!(number >> 16) || Variant(number) != variant) continue;
        if ((number & 0xffff) == language) return number;
        if (!found) found = number;
    }
    return found;
}

unsigned Handle(unsigned language, unsigned number)
{
    unsigned high = number;
    if (number >> 16)
    {
        const unsigned variant = Variant(number);
        high = variant ? 0xf000 | variant : 0xfffe;
    }
    return (language & 0xffff) | high << 16;
}

Script ScriptOf(unsigned language)
{
    switch (language & 0x3ff)
    {
    case 0x05: case 0x0e: case 0x15: case 0x18: case 0x1b: case 0x1c: case 0x24: return {1250, 0x02, 238};
    case 0x1a: // Croatian and Serbian, the latter in both scripts
        return (language & 0xffff) == 0xc1a ? Script{1251, 0x04, 204} : Script{1250, 0x02, 238};
    case 0x02: case 0x19: case 0x22: case 0x23: case 0x2f: return {1251, 0x04, 204};
    case 0x08: return {1253, 0x08, 161};
    case 0x1f: return {1254, 0x10, 162};
    case 0x25: case 0x26: case 0x27: return {1257, 0x80, 186};
    default: return {1252, 0x01, 0};
    }
}
} // namespace KeyboardFiles
