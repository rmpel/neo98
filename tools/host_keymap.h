// SPDX-License-Identifier: GPL-2.0-or-later
// Which keyboard map a machine runs with. The runtime has the tables of seven
// layouts of Windows 98 itself: German (KBDGR.KBD, 00000407), US English
// (KBDUS.KBD, 00000409), Spanish (KBDSP.KBD, 0000040A), Latin American
// (KBDLA.KBD, 0000080A), Norwegian (KBDNO.KBD, 00000414), French (KBDFR.KBD,
// 0000040C) and Russian (KBDRU.KBD, 00000419). Every other one comes from its
// file in the installation (src/keyboard_files.h). The host turns the
// physical key into a Windows key by the same layout (src/usb_keys.h), so a
// key types what its cap shows when the map is the layout of the keyboard in
// front of the host. This header decides the map from what it is given;
// tools/host_keymap_machine.h asks SDL, the system and the registry of
// Windows. docs/KEYBOARD-MAP.md.
//
// A map is a name: two letters for the seven ("DE"), for the others the eight
// digits of Windows ("0000041D", Swedish). A second layout of a language has
// the digits of the language, as in HKCU\Keyboard Layout\Preload, and behind
// "=" its own, as in Substitutes ("00000409=00020409", Dvorak).
#pragma once
#include "../src/usb_keys.h"
#include "../src/win98_code_pages.h"
#include "../src/win98_keyboard_layouts.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace HostKeymap
{
inline std::string Lower(std::string text)
{
    for (auto &c : text) c = char(tolower((unsigned char)c));
    return text;
}

inline std::string Trim(const std::string &text)
{
    size_t first = 0, last = text.size();
    while (first < last && isspace((unsigned char)text[first])) ++first;
    while (last > first && isspace((unsigned char)text[last - 1])) --last;
    return text.substr(first, last - first);
}

// The layouts of the installation (src/keyboard_files.h); null without a
// machine, then there are only the seven.
struct WindowsLayouts
{
    const Win98KeyboardTranslate::Layout *(*find)(unsigned number); // null without its file
    unsigned (*handle)(unsigned language, unsigned number);        // the one USER has for it
};
inline const WindowsLayouts *&Installation()
{
    static const WindowsLayouts *layouts = nullptr;
    return layouts;
}

inline const struct Built { const char *map; unsigned number; } BuiltMaps[] = {
    {"US", 0x409}, {"DE", 0x407}, {"ES", 0x40a}, {"LA", 0x80a}, {"NO", 0x414}, {"FR", 0x40c}, {"RU", 0x419}};

// The name of the layout `number` for `language`, null when there are no
// tables for it. The names stay for the whole run.
inline const char *MapOf(unsigned language, unsigned number)
{
    for (const auto &built : BuiltMaps)
        if (built.number == number && language == number) return built.map;
    if (!language || !Installation() || !Installation()->find(number)) return nullptr;
    char text[24];
    if (language == number) snprintf(text, sizeof text, "%08X", number);
    else snprintf(text, sizeof text, "%08X=%08X", language, number);
    static std::set<std::string> names;
    return names.insert(text).first->c_str();
}
// A layout by its number alone; 00010416 is a second layout of 0416.
inline const char *MapOf(unsigned number) { return MapOf(number & 0xffff, number); }

// The language of a map and the number of its layout.
struct Numbers { unsigned language = 0x409, number = 0x409; };
inline Numbers NumbersOf(const char *map)
{
    if (!map) return {};
    for (const auto &built : BuiltMaps)
        if (!strcmp(map, built.map)) return {built.number, built.number};
    const char *second = strchr(map, '=');
    const unsigned language = unsigned(strtoul(map, nullptr, 16));
    return {language, second ? unsigned(strtoul(second + 1, nullptr, 16)) : language};
}
// The handle of its layout, for src/usb_keys.h.
inline unsigned HandleOf(const char *map)
{
    const Numbers numbers = NumbersOf(map);
    return Installation() ? Installation()->handle(numbers.language, numbers.number) : numbers.language;
}
inline const Win98KeyboardTranslate::Layout *LayoutOf(const char *map)
{
    const unsigned number = NumbersOf(map).number;
    return Installation() ? Installation()->find(number) : Win98KeyboardTranslate::BuiltLayout(number);
}

// Eight digits, or two groups of them with "=" between.
inline const char *FromDigits(const std::string &text)
{
    if ((text.size() != 8 && text.size() != 17) || text.find_first_not_of("0123456789abcdefABCDEF=") != std::string::npos ||
        (text.size() == 17 && text[8] != '=')) return nullptr;
    const unsigned first = unsigned(strtoul(text.c_str(), nullptr, 16));
    return text.size() == 8 ? MapOf(first) : MapOf(first & 0xffff, unsigned(strtoul(text.c_str() + 9, nullptr, 16)));
}

// The map a person names (NEO98_KEYMAP): DE, US, ES, LA, NO, FR or RU, in
// either case, or the digits of any other layout of the installation.
inline const char *Named(const char *name)
{
    if (!name) return nullptr;
    const std::string text = Lower(Trim(name));
    if (text == "de") return "DE";
    if (text == "us") return "US";
    if (text == "es") return "ES";
    if (text == "no") return "NO";
    if (text == "la") return "LA";
    if (text == "fr") return "FR";
    if (text == "ru") return "RU";
    return FromDigits(text);
}

// The layouts the seven do not have, by their names in XKB. The variants
// that only change the dead keys or add characters to ALT GR are the layout
// itself, as for the seven.
inline const char *FromXkbName(const std::string &layout, const std::string &variant, bool plain)
{
    static const struct { const char *layout, *variant; unsigned number; } names[] = {
        {"gb", "", 0x809}, {"ie", "", 0x1809}, {"se", "", 0x41d}, {"dk", "", 0x406}, {"fi", "", 0x40b}, {"is", "", 0x40f},
        {"fo", "", 0x438}, {"it", "", 0x410}, {"pt", "", 0x816}, {"br", "", 0x10416}, {"nl", "", 0x413}, {"be", "", 0x80c},
        {"ch", "", 0x807}, {"ch", "de_nodeadkeys", 0x807}, {"ch", "de_mac", 0x807}, {"ch", "legacy", 0x807},
        {"ch", "fr", 0x100c}, {"ch", "fr_nodeadkeys", 0x100c}, {"ch", "fr_mac", 0x100c},
        {"pl", "", 0x10415}, {"pl", "qwertz", 0x415}, {"cz", "", 0x405}, {"cz", "qwerty", 0x10405},
        {"sk", "", 0x41b}, {"sk", "qwerty", 0x1041b}, {"hu", "", 0x40e}, {"hu", "standard", 0x40e},
        {"hr", "", 0x41a}, {"si", "", 0x424}, {"al", "", 0x41c}, {"tr", "", 0x41f}, {"tr", "f", 0x1041f},
        {"ee", "", 0x425}, {"lv", "", 0x426}, {"lt", "", 0x427}, {"gr", "", 0x408}, {"bg", "", 0x402}, {"by", "", 0x423},
        {"ua", "", 0x422}, {"ua", "winkeys", 0x422}, {"mk", "", 0x42f}, {"rs", "", 0xc1a}, {"rs", "latin", 0x10c1a},
        {"us", "dvorak", 0x20409}, {"us", "dvorak-l", 0x30409}, {"us", "dvorak-r", 0x40409}};
    for (const auto &name : names)
        if (layout == name.layout && (variant == name.variant || (!*name.variant && plain))) return MapOf(name.number);
    return nullptr;
}

// An XKB layout list ("at,us") with its variants ("nodeadkeys,"): the first
// layout is the one a session starts with. German and Austrian are the
// German layout; a variant that only changes the dead keys keeps it. Any
// other variant (Neo, Dvorak, ...) puts other characters on the keys. The
// variants of the French layout add characters to AltGr and keep the rest.
inline const char *FromXkb(const std::string &layouts, const std::string &variants = "")
{
    const std::string layout = Lower(Trim(layouts.substr(0, layouts.find(','))));
    const std::string variant = Lower(Trim(variants.substr(0, variants.find(','))));
    static const char *const same[] = {"", "basic", "nodeadkeys", "deadacute", "deadgraveacute", "deadtilde",
                                       "mac", "mac_nodeadkeys", "intl", "alt-intl", "euro"};
    bool plain = false;
    for (const char *name : same) plain = plain || variant == name;
    if (layout == "fr" && (plain || variant == "azerty" || variant == "latin9" || variant == "latin9_nodeadkeys" ||
                           variant == "oss" || variant == "oss_latin9" || variant == "oss_nodeadkeys")) return "FR";
    // The variants of the Russian layout for PC keyboards differ in some signs.
    if (layout == "ru" && (plain || variant == "winkeys" || variant == "legacy")) return "RU";
    if (plain && (layout == "de" || layout == "at")) return "DE";
    if (plain && layout == "us") return "US";
    if (plain && layout == "es") return "ES";
    if (plain && layout == "no") return "NO";
    if (plain && layout == "latam") return "LA";
    return FromXkbName(layout, variant, plain);
}

// A keymap of the Linux console (KEYMAP= of /etc/vconsole.conf): "de",
// "de-latin1-nodeadkeys", "at-nodeadkeys" are German, "us" is US English,
// "es" Spanish, "la-latin1" Latin American, "fr-latin9" French ("fr-bepo" is
// another layout); "de_CH-latin1" is Swiss.
inline const char *FromConsole(const std::string &keymap)
{
    const std::string name = Lower(Trim(keymap));
    const std::string base = name.substr(0, name.find('-'));
    if (base == "de" || base == "at") return "DE";
    if (base == "us") return "US";
    if (base == "es") return "ES";
    if (base == "no") return "NO";
    if (base == "la") return "LA";
    if (base == "ru" || base == "ruwin_alt" || base == "ruwin_cplk" || base == "ruwin_ct_sh") return "RU";
    if (base == "fr" && name.find("bepo") == std::string::npos && name.find("dvorak") == std::string::npos) return "FR";
    static const struct { const char *base, *layout, *variant; } names[] = {
        {"uk", "gb", ""}, {"se", "se", ""}, {"sv", "se", ""}, {"dk", "dk", ""}, {"fi", "fi", ""}, {"is", "is", ""},
        {"it", "it", ""}, {"it2", "it", ""}, {"pt", "pt", ""}, {"br", "br", ""}, {"be", "be", ""}, {"nl", "nl", ""},
        {"nl2", "nl", ""}, {"sg", "ch", ""}, {"de_ch", "ch", ""}, {"sf", "ch", "fr"}, {"fr_ch", "ch", "fr"}, {"pl", "pl", ""},
        {"pl2", "pl", ""}, {"cz", "cz", "qwerty"}, {"hu", "hu", ""}, {"croat", "hr", ""}, {"slovene", "si", ""},
        {"trq", "tr", ""}, {"trf", "tr", "f"}, {"dvorak", "us", "dvorak"}};
    for (const auto &one : names)
        if (base == one.base) return FromXkbName(one.layout, one.variant, !*one.variant);
    return nullptr;
}

// The layout name Windows keeps (HKCU\Keyboard Layout\Preload\1), with the
// one that stands in for it behind "=".
inline const char *FromWindows(const std::string &id) { return FromDigits(Trim(id)); }

// The name of Windows for a map: the language, with its own digits only.
inline std::string WindowsId(const char *map)
{
    char text[12];
    snprintf(text, sizeof text, "%08X", NumbersOf(map).language);
    return text;
}

// What the layout of the session puts on five keys without a modifier, as
// characters: the key right of T, right of 0, right of L, left of Backspace
// and left of Return (above it on a keyboard with a wide Return). German gives z, sharp s and o umlaut, US English y, minus and
// semicolon. Both Spanish layouts give y, apostrophe and n tilde; the fourth
// key is an inverted question mark in Latin America and an inverted
// exclamation mark in Spain. French gives y, a closing parenthesis, m and an
// equals sign. A Mac's French keyboard has a minus there, as a Belgian PC's has,
// and is told from it by the fifth key: a grave accent, not a micro sign.
// Russian gives the letters en and zhe, and a minus.
inline const char *FromKeys(unsigned right_of_t, unsigned right_of_zero, unsigned right_of_l, unsigned left_of_backspace,
                            unsigned left_of_return)
{
    if (right_of_t == 'y' && right_of_zero == ')' && right_of_l == 'm' &&
        (left_of_backspace == '=' || (left_of_backspace == '-' && left_of_return == '`'))) return "FR";
    if (right_of_t == 0x43d && right_of_zero == '-' && right_of_l == 0x436) return "RU";
    if (right_of_t == 'y' && right_of_zero == '+' && right_of_l == 0xf8) return "NO";
    if (right_of_t == 'z' && right_of_zero == 0xdf && right_of_l == 0xf6) return "DE";
    if (right_of_t == 'y' && right_of_zero == '-' && right_of_l == ';') return "US";
    if (right_of_t == 'y' && right_of_zero == '\'' && right_of_l == 0xf1)
    {
        if (left_of_backspace == 0xbf) return "LA";
        if (left_of_backspace == 0xa1) return "ES";
    }
    return nullptr;
}

// What a layout has on a key without a modifier, as a character of Unicode;
// 0 for nothing. `dead` when it waits for the next key.
inline unsigned BaseCharacter(const Win98KeyboardTranslate::Layout &layout, const Win98CodePages::Page &page, unsigned usage, bool &dead)
{
    using namespace Win98KeyboardTranslate;
    const unsigned scan = UsbKeys::CharacterScan(usage);
    const unsigned key = layout.scans ? layout.scans[scan] : UsbKeys::Map(usage, layout.language, true).vk;
    const int at = key ? Find(layout.state[0].keys, layout.state[0].count, key) : -1;
    if (at < 0) return 0;
    const unsigned character = layout.state[0].chars[at];
    dead = IsDeadKey(layout, 0, character);
    return character < 0x80 ? character : page.high[character - 0x80];
}
inline bool IsLetter(unsigned character)
{
    return (character >= 'a' && character <= 'z') || (character >= 0xc0 && character != 0xd7 && character != 0xf7);
}

// How well a layout is the one of the session: the number of signs that
// differ, ~0u when a letter does or the session says too little. `session`
// has the character of each USB usage of SDL's, 0 where it has none (X11 and
// Wayland give none for a dead key, macOS the accent itself).
inline unsigned Misses(const unsigned (&session)[256], const Win98KeyboardTranslate::Layout &layout, const Win98CodePages::Page &page)
{
    unsigned letters = 0, misses = 0;
    for (unsigned usage = 4; usage < 256; ++usage)
    {
        const unsigned wanted = session[usage];
        if (!wanted || !UsbKeys::CharacterScan(usage)) continue;
        bool dead = false;
        const unsigned got = BaseCharacter(layout, page, usage, dead);
        if (got == wanted) letters += IsLetter(got);
        else if (IsLetter(wanted) || (IsLetter(got) && !dead)) return ~0u;
        else ++misses;
    }
    return letters < 20 ? ~0u : misses;
}

// The layout of the session among all there are: the one with the fewest
// other signs, of several the first. The caller puts the ones Windows is set
// to first (a Polish keyboard has the caps of a US one, and a person may have
// chosen another layout for the same caps). The French keyboard of a Mac has
// some signs of the Belgian layout and is French all the same. Where the
// session says too little for that, the five keys of the seven decide.
struct Candidate { const char *map; const Win98CodePages::Page *page; };
inline const char *FromSession(const unsigned (&session)[256], const std::vector<Candidate> &maps)
{
    const char *known = FromKeys(session[0x1c], session[0x2d], session[0x33], session[0x2e], session[0x31]);
    if (known && !strcmp(known, "FR") && session[0x31] == '`') return known;
    const char *best = nullptr;
    unsigned fewest = 9;
    for (const auto &one : maps)
        if (const auto *layout = LayoutOf(one.map))
            if (const unsigned misses = Misses(session, *layout, *one.page); misses < fewest)
            {
                best = one.map;
                fewest = misses;
            }
    return best ? best : known;
}

// Whether a layout has the letters A to Z; the Russian and the Greek one have
// not.
inline bool Latin(const char *map)
{
    const auto *layout = LayoutOf(map);
    if (!layout) return true;
    const auto &plain = layout->state[0];
    const int at = Win98KeyboardTranslate::Find(plain.keys, plain.count, 'A');
    return at >= 0 && plain.chars[at] < 0x80;
}

// How many letters of a layout the code page of Windows does not have: a
// Greek keyboard is of no use to a Western installation, a Hungarian one is
// (two letters come out as others, as on a real PC).
inline unsigned ForeignLetters(const Win98KeyboardTranslate::Layout &layout, const Win98CodePages::Page &own,
                               const Win98CodePages::Page &windows)
{
    unsigned foreign = 0;
    for (unsigned i = 0; i < layout.state[0].count; ++i)
        if (const unsigned character = layout.state[0].chars[i]; character >= 0x80 && IsLetter(own.high[character - 0x80]))
            foreign += own.high[character - 0x80] != windows.high[character - 0x80];
    return foreign;
}

// NAME=value or NAME="value" of a shell-style file.
inline std::string Field(const std::string &text, const char *name)
{
    const size_t length = strlen(name);
    size_t at = 0;
    while (at < text.size())
    {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trim(text.substr(at, end - at));
        if (line.size() > length && !line.compare(0, length, name) && line[length] == '=')
        {
            std::string value = Trim(line.substr(length + 1));
            if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0])
                value = value.substr(1, value.size() - 2);
            return value;
        }
        at = end + 1;
    }
    return "";
}

// Option "XkbLayout" "de" of an InputClass of xorg.conf.d (localectl writes
// /etc/X11/xorg.conf.d/00-keyboard.conf so).
inline std::string XorgOption(const std::string &text, const char *option)
{
    const std::string lower = Lower(text), wanted = "\"" + Lower(option) + "\"";
    size_t at = 0;
    while ((at = lower.find(wanted, at)) != std::string::npos)
    {
        const size_t line = lower.rfind('\n', at) + 1;
        if (Trim(lower.substr(line, at - line)) == "option")
        {
            const size_t open = text.find('"', at + wanted.size());
            const size_t close = open == std::string::npos ? open : text.find('"', open + 1);
            const size_t end = text.find('\n', at);
            if (close != std::string::npos && (end == std::string::npos || close < end))
                return text.substr(open + 1, close - open - 1);
        }
        at += wanted.size();
    }
    return "";
}

inline std::string ReadText(const std::string &path)
{
    std::string text;
    if (FILE *file = fopen(path.c_str(), "rb"))
    {
        char buffer[4096];
        size_t got = 0;
        while ((got = fread(buffer, 1, sizeof buffer, file)) > 0 && text.size() < 65536) text.append(buffer, got);
        fclose(file);
    }
    return text;
}

// The keyboard of the system, as localectl shows it, from its files below
// `root` ("" for this machine): /etc/default/keyboard (Debian, Ubuntu),
// /etc/X11/xorg.conf.d/00-keyboard.conf and /etc/vconsole.conf (systemd's
// localed). `detail` says which file named which layout.
inline const char *FromSystem(const std::string &root, std::string &detail)
{
    detail.clear();
    const std::string debian = ReadText(root + "/etc/default/keyboard");
    if (const std::string layout = Field(debian, "XKBLAYOUT"); !layout.empty())
    {
        detail = "/etc/default/keyboard " + layout;
        return FromXkb(layout, Field(debian, "XKBVARIANT"));
    }
    const std::string xorg = ReadText(root + "/etc/X11/xorg.conf.d/00-keyboard.conf");
    if (const std::string layout = XorgOption(xorg, "XkbLayout"); !layout.empty())
    {
        detail = "/etc/X11/xorg.conf.d/00-keyboard.conf " + layout;
        return FromXkb(layout, XorgOption(xorg, "XkbVariant"));
    }
    const std::string console = ReadText(root + "/etc/vconsole.conf");
    if (const std::string layout = Field(console, "XKBLAYOUT"); !layout.empty())
    {
        detail = "/etc/vconsole.conf " + layout;
        return FromXkb(layout, Field(console, "XKBVARIANT"));
    }
    if (const std::string keymap = Field(console, "KEYMAP"); !keymap.empty())
    {
        detail = "/etc/vconsole.conf " + keymap;
        return FromConsole(keymap);
    }
    return nullptr;
}

// The layouts a session has, by the map of the keyboard and the ones Windows
// has in HKCU\Keyboard Layout\Preload\1, 2 and so on. A machine with one
// layout has the one of the map. A person can have added others in the
// Keyboard applet, and a layout without Latin letters (Russian, Greek) has
// another beside it; Windows changes between them (left ALT and SHIFT), and
// all stay. A map Windows does not have yet takes the place of the first
// Latin layout; with a Russian one alone, US English is the other.
inline std::vector<const char *> Layouts(const char *map, const std::vector<std::string> &preload)
{
    std::vector<const char *> list;
    bool has_map = false;
    for (const auto &id : preload)
        if (const char *name = FromWindows(id))
        {
            bool known = false;
            for (const char *other : list) known = known || NumbersOf(other).language == NumbersOf(name).language;
            if (known) continue;
            list.push_back(name);
            has_map = has_map || !strcmp(name, map);
        }
    if (list.size() < 2 && Latin(map) && (list.empty() || Latin(list[0]))) return {map};
    if (!has_map)
    {
        // Windows has one layout for each language.
        const auto same = [&](const char *name) { return NumbersOf(name).language == NumbersOf(map).language; };
        size_t at = 0;
        while (at < list.size() && !same(list[at])) ++at;
        if (at == list.size() && Latin(map))
            for (at = 0; at < list.size() && !Latin(list[at]);) ++at;
        if (at < list.size()) list[at] = map;
        else if (!Latin(map)) list.insert(list.begin(), map);
        else list.push_back(map);
    }
    if (list.size() == 1 && !Latin(list[0])) list.push_back("US");
    return list;
}
// The same as one text for ConfigureKeyboardLayout, the layout programs start
// with first.
inline std::string Joined(const std::vector<const char *> &layouts, const char *first)
{
    std::string text;
    for (const char *name : layouts)
        if (!strcmp(name, first)) text = name;
    for (const char *name : layouts)
        if (text != name && strcmp(name, first)) text += (text.empty() ? "" : ",") + std::string(name);
    return text;
}

struct Choice
{
    const char *map = "US";
    const char *source = "default";
    std::string detail;
    // The handle of the layout, for src/usb_keys.h; without an installation
    // its language.
    unsigned Language() const { return HandleOf(map); }
};

// In this order: the map a person named (NEO98_KEYMAP), the layout of the
// session the host has its window in, the keyboard configured for the
// system, the layout installed in Windows, US English. A source that names
// a layout there are no tables for gives way to the next.
inline Choice Decide(const char *named, const char *session, const std::string &session_detail, const char *system,
                     const std::string &system_detail, const char *windows, const std::string &windows_detail)
{
    Choice choice;
    if (named) { choice.map = named; choice.source = "NEO98_KEYMAP"; }
    else if (session) { choice.map = session; choice.source = "session"; choice.detail = session_detail; }
    else if (system) { choice.map = system; choice.source = "system"; choice.detail = system_detail; }
    else if (windows) { choice.map = windows; choice.source = "Windows"; choice.detail = windows_detail; }
    else
    {
        choice.detail = session_detail;
        if (!system_detail.empty()) choice.detail += (choice.detail.empty() ? "" : "; ") + system_detail;
        if (!windows_detail.empty()) choice.detail += (choice.detail.empty() ? "" : "; ") + windows_detail;
    }
    return choice;
}
} // namespace HostKeymap
