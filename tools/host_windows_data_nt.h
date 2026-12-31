// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The tables of the core out of the files of Windows NT 3.51. The core is that
// of Windows 98, whose files hold them in its own shapes; NT has the same
// facts in other files: the code pages (C_*.NLS), CTYPE.NLS, L_INTL.NLS,
// SORTKEY.NLS and UNICODE.NLS, and the pictures and menus of the window manager
// in WINSRV.DLL. Included by host_windows_data.h.
namespace HostWindowsData {
struct NtNls {
    Bytes ctype, casing, sortkey, sorttables, unicode;
    static unsigned half(const Bytes &b, size_t at) { return at + 1 < b.size() ? b[at] | unsigned(b[at + 1]) << 8 : 0u; }
    static unsigned byte(const Bytes &b, size_t at) { return at < b.size() ? b[at] : 0u; }
    // CT_CTYPE1 and CT_CTYPE3 of a character: a list of three words each and
    // three steps (8, 4 and 4 bits) to the number in that list.
    unsigned type(unsigned c, unsigned which) const {
        const unsigned base = 2 + half(ctype, 2);
        const unsigned first = half(ctype, base + (c >> 8) * 2), second = half(ctype, base + first + ((c >> 4) & 15) * 2);
        return half(ctype, 4 + byte(ctype, base + second + (c & 15)) * 6 + which * 2);
    }
    unsigned cased(unsigned c, bool upper) const {
        const unsigned base = (upper ? 2 : 1 + half(casing, 2)) * 2;
        const unsigned first = half(casing, base + (c >> 8) * 2), second = half(casing, base + (first + ((c >> 4) & 15)) * 2);
        return (c + half(casing, base + (second + (c & 15)) * 2)) & 0xffff;
    }
    // Where table `number` of UNICODE.NLS starts, in bytes; each begins with
    // its length in words.
    size_t table(unsigned number) const {
        size_t at = 0;
        while (number-- && half(unicode, at)) at += half(unicode, at) * 2;
        return at;
    }
    // The character without its mark, for one that can be taken apart.
    unsigned plain(unsigned c) const {
        const size_t base = table(6) + 2;
        const unsigned first = half(unicode, base + (c >> 8) * 2), second = half(unicode, base + (first + ((c >> 4) & 15)) * 2);
        const size_t leaf = base + (second + (c & 15) * 2) * 2;
        return half(unicode, leaf) ? half(unicode, leaf + 2) : 0;
    }
    // UNICODE.NLS of Windows 98: a bit for each non-spacing character, then
    // the same two tables, to take a character apart and to put it together.
    Bytes composition() const {
        Bytes out(8192);
        for (unsigned c = 0; c < 65536; ++c)
            if ((type(c, 2) & 1) && !plain(c)) out[c >> 3] |= 1u << (c & 7);
        const size_t from = table(6);
        if (from < unicode.size()) out.insert(out.end(), unicode.begin() + from, unicode.end());
        out.resize(sizeof OriginalUnicodeComposition);
        return out;
    }
    // CP_*.NLS of Windows 98 out of C_*.NLS. `sorted` for the ANSI page, whose
    // file has the character types and sort weights as well.
    Bytes page(const Bytes &nt, bool sorted) const {
        const size_t head = half(nt, 0) * 2, wide = head + 2;
        if (head != 26 || nt.size() < 65536 + wide + 512 || half(nt, 6) > 0xffff) return {};
        const bool glyphs = half(nt, wide + 512) == 256;
        const size_t back = nt.size() - 65536;
        const auto character = [&](unsigned c) { return half(nt, wide + c * 2); };
        const auto narrowed = [&](unsigned c) { return byte(nt, back + c); };
        Bytes out(76);
        const auto begin = [&](unsigned number) {
            const unsigned at = unsigned(out.size() / 2);
            for (unsigned i = 0; i < 4; ++i) out[number * 4 + i] = at >> (8 * i);
        };
        begin(1);
        out.insert(out.end(), nt.begin() + 4, nt.begin() + 26);
        begin(2);
        out.insert(out.end(), nt.begin() + wide, nt.begin() + wide + 512);
        if (glyphs) { begin(3); out.insert(out.end(), nt.begin() + wide + 514, nt.begin() + wide + 1026); }
        begin(5);
        // Unicode to the page in three steps; equal parts are kept once.
        std::vector<unsigned> trie(256);
        std::vector<std::pair<std::vector<unsigned>, unsigned>> kept;
        const auto keepBlock = [&](const std::vector<unsigned> &block) {
            for (const auto &old : kept) if (old.first == block) return old.second;
            const unsigned at = unsigned(trie.size());
            kept.push_back({block, at}); trie.insert(trie.end(), block.begin(), block.end());
            return at;
        };
        for (unsigned high = 0; high < 256; ++high) {
            std::vector<unsigned> middle(16);
            for (unsigned m = 0; m < 16; ++m) {
                std::vector<unsigned> leaf(16);
                for (unsigned i = 0; i < 16; ++i) leaf[i] = narrowed(high << 8 | m << 4 | i);
                middle[m] = keepBlock(leaf);
            }
            trie[high] = keepBlock(middle);
        }
        for (unsigned value : trie) word(out, value);
        // Upper and lower case, only to a character the page really has.
        for (bool upper : {true, false}) {
            begin(upper ? 6 : 7);
            for (unsigned i = 0; i < 256; ++i) {
                const unsigned other = cased(character(i), upper), to = narrowed(other);
                out.push_back(character(to) == other ? to : i);
            }
        }
        begin(12);
        for (unsigned i = 0; i < 256; ++i) {
            const unsigned base = sorted ? plain(character(i)) : 0, to = narrowed(base);
            out.push_back(base && character(to) == base ? to : i);
        }
        begin(13);
        for (unsigned i = 0; i < 256; ++i)
            for (unsigned part = 0; part < 2; ++part) word(out, sorted ? half(sortkey, 4 + character(i) * 4 + part * 2) : 0);
        begin(14);
        // The characters that sort as two (AE, ss and so on), in pairs.
        for (size_t at = 0; sorted && at + 8 < sorttables.size(); at += 2)
            if (half(sorttables, at) == 'A' && half(sorttables, at + 2) == 'E') {
                const unsigned count = half(sorttables, at - 4) && half(sorttables, at - 4) < 64 ? half(sorttables, at - 4) : 9;
                for (unsigned i = 0; i < count * 2; ++i) word(out, half(sorttables, at + i * 2));
                break;
            }
        begin(15);
        for (unsigned i = 0; i < 256; ++i) word(out, sorted ? type(character(i), 0) : 0);
        return out;
    }
};

// What Windows 98 has in tables of GDI and USER and NT has nowhere: the values
// of the interfaces (OBJ_, *_CHARSET, FS_, DFC_ and DFCS_) in the order in
// which the core counts them.
inline void ntConstants() {
    static const unsigned char types[13] = {1, 2, 6, 5, 7, 8, 3, 3, 3, 0, 4, 13, 85}, offsets[8] = {0xf7, 0x18, 0x1a, 0, 0, 0x20, 0x1c, 0x1e};
    std::memcpy(OriginalGdiObjectTypes, types, sizeof types);
    std::memcpy(OriginalGdiCurrentOffsets, offsets, sizeof offsets);
    static const unsigned charset[3][14] = {
        {0, 128, 129, 130, 134, 136, 177, 178, 161, 162, 186, 238, 204, 222},
        {1252, 932, 949, 1361, 936, 950, 1255, 1256, 1253, 1254, 1257, 1250, 1251, 874},
        {1, 1 << 17, 1 << 19, 1 << 21, 1 << 18, 1 << 20, 1 << 5, 1 << 6, 1 << 3, 1 << 4, 1 << 7, 1 << 1, 1 << 2, 1 << 16}};
    std::memcpy(OriginalGdiCharsetInfo, charset, sizeof charset);
    // DrawFrameControl: the kind of control, then its states.
    static const unsigned short controls[] = {
        1, 0, 0x200, 0x1000, 0x100, 1, 0x201, 0x1001, 0x101, 3, 0x203, 0x1003, 4, 0x204, 0x1004, 2, 0x202, 0x1002, 0x102,
        0x40, 0x240, 0x1040, 0x140, 0x41, 0x241, 0x1041, 0x141, 0x43, 0x243, 0x1043, 0xfffe,
        0xffff, 0, 0x100, 0, 0x100, 0, 0x100, 0, 0x100, 0, 0x100, 1, 0x101, 0xfffe,
        1, 0x80, 0x280, 0x1080, 0x180, 0xfffe,
        3, 8, 0, 0x4200, 0x1000, 0x100, 1, 0x4201, 0x1001, 0x101, 3, 0x4203, 0x1003, 0x103, 2, 0x4202, 0x1002, 0x102, 0xfffe,
        2, 0, 1, 2, 8, 0x1008, 0x108, 0x10, 0x1010, 0x110, 0xfffe,
        4, 2, 0, 0x400, 0x200, 0x600, 0x500, 1, 0x401, 0x201, 0x601, 0x501, 8, 0x408, 0x208, 0x608, 0x508, 0xfffe,
        5, 0x40, 0x43, 0x42, 0x41, 0xfffe};
    unsigned at = 0, kind = 0; bool first = true;
    for (unsigned value : controls) {
        if (first) { kind = value; first = false; continue; }
        if (value == 0xfffe) { first = true; continue; }
        if (at == Win98UserResources::StripCount) break;
        Win98UserResources::StripCalls[at][0] = kind; Win98UserResources::StripCalls[at++][1] = value;
    }
    // The palette for 256 colours: the ten first and ten last of the system,
    // between them the cube of six steps and greys.
    using namespace Win98GdiPalette;
    unsigned next = 10;
    for (unsigned i = 0; i < 10; ++i) { HalftoneColors[i] = DefaultColors[i]; HalftoneColors[246 + i] = DefaultColors[10 + i]; }
    for (unsigned i = 0; i < 216; ++i) {
        const unsigned c = i % 6 * 51 | i / 6 % 6 * 51 << 8 | i / 36 * 51 << 16;
        bool system = false;
        for (unsigned known : DefaultColors) system |= known == c;
        if (!system) HalftoneColors[next++] = 0x4000000 | c;
    }
    for (unsigned grey = 8; next < 246; grey += 8) HalftoneColors[next++] = 0x4000000 | grey * 0x10101;
}

// The cursors, icons and menus of WINSRV.DLL under the numbers the core knows
// from USER.EXE (win98_image_resource.h).
inline bool ntPictures(const Bytes &data) {
    Reader server{data};
    unsigned language = 0x409;
    const auto put = [](unsigned type, unsigned id, const Bytes &bytes) {
        for (const auto &r : OriginalImageResources)
            if (r.type == type && r.id == id && !r.name[0] && bytes.size() <= r.size) {
                std::memset(const_cast<unsigned char *>(r.data), 0, r.size);
                std::memcpy(const_cast<unsigned char *>(r.data), bytes.data(), bytes.size());
                return true;
            }
        return false;
    };
    // A group of one picture: the entry with the most colours up to 16.
    const auto group = [&](unsigned type, unsigned from, unsigned to, unsigned picture) {
        Reader probe{data};
        const Bytes list = probe.peResource(type, from, language);
        Reader r{list};
        if (!probe.ok || !r.get(4, 2)) return false;
        unsigned best = 0;
        for (unsigned i = 1; i < r.get(4, 2); ++i) if (type == 14 && r.get(12 + i * 14, 2) >= r.get(12 + best * 14, 2)) best = i;
        Bytes one = r.slice(0, 4), entry = r.slice(6 + best * 14, 12);
        word(one, 1); one.insert(one.end(), entry.begin(), entry.end()); word(one, picture);
        const Bytes image = probe.peResource(type == 14 ? 3 : 1, r.get(18 + best * 14, 2), language);
        return r.ok && probe.ok && put(type, to, one) && put(type == 14 ? 3 : 1, picture, image);
    };
    static const unsigned cursors[] = {32512, 32513, 32514, 32515, 32516, 32642, 32643, 32644, 32645, 32646, 32648, 32650, 32651, 32650, 32512, 32641};
    for (unsigned i = 0; i < 16; ++i) if (!group(12, cursors[i], 100 + i, 20 + i)) return false;
    // The cursors of a mouse wheel came with Windows 98; here the plain ones.
    for (unsigned i = 0; i < 11; ++i) if (!group(12, i < 3 ? 32646 : 32516, 32652 + i, 36 + i)) return false;
    static const unsigned icons[][3] = {{32512, 100, 1}, {32515, 101, 7}, {32514, 102, 9}, {32513, 103, 11}, {32516, 104, 13}, {32517, 105, 15}, {32512, 1000, 18}};
    for (const auto &i : icons)
        if (!group(14, i[0], i[1], i[2])) {
            // The icon of an application has two colours only and is larger.
            if (i[0] != 32512 || !group(14, 32517, i[1], i[2])) return false;
        }
    unsigned large[32 * 32];
    for (const auto &r : OriginalImageResources)
        if (r.type == 3 && r.id == 15 && !icon(Bytes(r.data, r.data + r.size), large, 32)) return false;
    const auto shrink = [&](unsigned *to, unsigned size) {
        for (unsigned y = 0; y < size; ++y) for (unsigned x = 0; x < size; ++x)
            to[y * size + x] = large[(2 * y + 1) * 16 / size * 32 + (2 * x + 1) * 16 / size];
    };
    using namespace Win98UserResources;
    shrink(DefaultIcon10, 10); shrink(DefaultIcon12, 12); shrink(DefaultIcon14, 14);
    shrink(DefaultIcon16, 16); shrink(DefaultIcon22, 22); shrink(DefaultIcon32, 32);
    if (!copy(OriginalSystemMenu1, server.peResource(4, 1, language)) || !copy(OriginalSystemMenu2, server.peResource(4, 2, language))) return false;
    // An edit field of NT 3.51 has no menu of its own: one line, a separator.
    Bytes edit(4); word(edit, 0x880); word(edit, 0); word(edit, 0);
    if (!copy(OriginalEditMenu, edit)) return false;
    // The twenty colours of the system palette, red in the low byte.
    static const unsigned char head[] = {0, 0, 0, 0, 128, 0, 0, 0, 0, 128, 0, 0, 128, 128, 0, 0, 0, 0, 128, 0};
    for (auto at = data.begin(); (at = std::search(at, data.end(), head, head + sizeof head)) != data.end(); ++at) {
        const Bytes colours = server.slice(size_t(at - data.begin()), 80);
        Reader r{colours};
        if (r.get(28, 4) == 0xc0c0c0 && r.get(76, 4) == 0xffffff && copy(Win98GdiPalette::DefaultColors, colours)) return server.ok;
    }
    return false;
}

// LOCALE.NLS in the shape of Windows 98, whose records have some values more
// than those of NT 3.51: the two-letter names of ISO, the names of the money, a
// month with its year, the pages of the Macintosh and of EBCDIC and the paper.
inline Bytes ntLocales(const Bytes &data) {
    Reader r{data};
    const unsigned count = r.get(0, 4), calendars = r.get(8, 4) * 2;
    if (!r.ok || count > 1024 || calendars > data.size()) return {};
    Bytes out(data.begin(), data.begin() + std::min(data.size(), size_t(12 + count * 8)));
    const auto set = [&](size_t at, unsigned value) { for (unsigned i = 0; i < 4; ++i) out[at + i] = value >> (8 * i); };
    for (unsigned i = 0; i < count && r.ok; ++i) {
        const unsigned from = r.get(16 + i * 8, 4) * 2;
        // The words where the 66 texts start; the last is empty.
        const auto text = [&](unsigned n) {
            const unsigned a = from + r.get(from + n * 2, 2) * 2, b = from + r.get(from + n * 2 + 2, 2) * 2;
            return b > a ? r.slice(a, b - a) : Bytes{0, 0};
        };
        const auto plainText = [](const char *t) { Bytes b; do word(b, (unsigned char)*t); while (*t++); return b; };
        const auto iso = [&](unsigned n, bool small) {
            Bytes b = text(n);
            b.resize(4);
            if (small) for (unsigned k = 0; k < 4; k += 2) if (b[k] >= 'A' && b[k] <= 'Z') b[k] += 32;
            word(b, 0);
            return b;
        };
        std::vector<Bytes> texts;
        for (unsigned n = 0; n < 65; ++n) {
            texts.push_back(text(n));
            if (n == 1) texts.push_back(iso(1, true));
            if (n == 4) texts.push_back(iso(4, false));
            if (n == 12) { texts.push_back(text(12)); texts.push_back(text(12)); }
            if (n == 23) texts.push_back(plainText("MMMM yyyy"));
        }
        texts.push_back(Bytes{0, 0});
        Bytes record(146), values = r.slice(from + 134, 68);
        record.insert(record.end(), values.begin(), values.end());
        const auto value = [&](const char *t, size_t end) { const Bytes b = plainText(t); record.insert(record.end(), b.begin(), b.end()); record.resize(end); };
        value("10000", 226); value("500", 238);
        values = r.slice(from + 202, 4); record.insert(record.end(), values.begin(), values.end());
        value(!values.empty() && values[0] == '1' ? "1" : "9", 246);
        values = r.slice(from + 206, 104); record.insert(record.end(), values.begin(), values.end());
        for (unsigned n = 0; n < texts.size() && n < 71; ++n) {
            const unsigned at = unsigned(record.size() / 2);
            record[n * 2] = at; record[n * 2 + 1] = at >> 8;
            record.insert(record.end(), texts[n].begin(), texts[n].end());
        }
        set(16 + i * 8, unsigned(out.size() / 2));
        out.insert(out.end(), record.begin(), record.end());
    }
    set(8, unsigned(out.size() / 2));
    // The calendars: NT 3.51 knows the first year of an era but not its day, and
    // no year up to which two digits belong to this century.
    const unsigned kinds = r.get(4, 4);
    if (kinds > 256) return {};
    Bytes list, bodies;
    for (unsigned i = 0; i < kinds && r.ok; ++i) {
        const unsigned number = r.get(calendars + i * 4, 2), from = r.get(calendars + i * 4 + 2, 2) * 2, eras = r.get(from, 2);
        if (eras > 1024) return {};
        Bytes body, items;
        unsigned at = from + r.get(from + 6, 2) * 2;
        for (unsigned k = 0; k < eras && r.ok; ++k) {
            const unsigned step = r.get(at + 2, 2);
            if (step < 3) return {};
            const Bytes rest = r.slice(at + 4, step * 2 - 4);
            word(items, 1); word(items, 1); word(items, r.get(at, 2)); word(items, step + 2);
            items.insert(items.end(), rest.begin(), rest.end());
            at += step * 2;
        }
        const char *last = number < 3 ? "2029" : "99";
        const unsigned text = 6, first = text + unsigned(std::strlen(last)) + 1;
        for (unsigned value : {eras, 0u, 0u, text, first, first + unsigned(items.size() / 2)}) word(body, value);
        do word(body, (unsigned char)*last); while (*last++);
        body.insert(body.end(), items.begin(), items.end());
        word(list, number); word(list, unsigned(kinds * 2 + bodies.size() / 2));
        bodies.insert(bodies.end(), body.begin(), body.end());
    }
    out.insert(out.end(), list.begin(), list.end());
    out.insert(out.end(), bodies.begin(), bodies.end());
    word(out, 0);
    return r.ok ? out : Bytes{};
}

template<class Read> bool LoadNt(Read read, std::string &error) {
    const std::string system = std::string(WindowsVersion::SystemDirectory()) + "\\";
    const auto file = [&](const std::string &path, Bytes &data) {
        if (!read(path.c_str(), data) || data.empty()) { error = "Missing Windows NT file " + path + "."; return false; }
        identify(data);
        return true;
    };
    const auto invalid = [&](const char *name) { error = std::string("Unsupported or damaged Windows NT data in ") + name + "."; return false; };
    NtNls nls;
    Bytes data;
    if (!file(system + "CTYPE.NLS", nls.ctype) || !file(system + "L_INTL.NLS", nls.casing) || !file(system + "SORTKEY.NLS", nls.sortkey) ||
        !file(system + "SORTTBLS.NLS", nls.sorttables) || !file(system + "UNICODE.NLS", nls.unicode)) return false;
    if (!copy(OriginalUnicodeComposition, nls.composition())) return invalid("UNICODE.NLS");
#define NEO98_NT_PAGE(number, target) \
    if (!file(system + "C_" #number ".NLS", data)) return false; \
    if (!codePage(data = nls.page(data, number == 1252)) || !copy(target, data)) return invalid("C_" #number ".NLS")
    NEO98_NT_PAGE(1252, OriginalCodePage1252);
    NEO98_NT_PAGE(437, OriginalCodePage437);
    NEO98_NT_PAGE(850, OriginalCodePage850);
    NEO98_NT_PAGE(866, OriginalCodePage866);
#undef NEO98_NT_PAGE
    if (!file(system + "KERNEL32.DLL", data)) return false;
    Reader kernel{data};
    unsigned language = 0;
    const Bytes messages = kernel.peResource(11, 1, language);
    if (messages.empty() || messages.size() > sizeof Win98MessageTable::Data) return invalid("KERNEL32.DLL");
    std::memset(Win98MessageTable::Data, 0, sizeof Win98MessageTable::Data);
    std::memcpy(Win98MessageTable::Data, messages.data(), messages.size());
    Win98MessageTable::Bytes = unsigned(messages.size()); Win98MessageTable::Language = language;
    if (!loadKernelNames(kernel) || OriginalLanguageNames.empty() || OriginalCountryNames.empty()) return invalid("KERNEL32.DLL names");
    const Bytes ansi(OriginalCodePage1252.bytes, OriginalCodePage1252.bytes + OriginalCodePage1252.size),
                oem(OriginalCodePage437.bytes, OriginalCodePage437.bytes + OriginalCodePage437.size);
    const auto character = [](const Bytes &page, unsigned c) { return NtNls::half(page, NtNls::half(page, 8) * 2 + c * 2); };
    for (unsigned i = 0; i < 128; ++i) {
        const unsigned c = character(ansi, 128 + i), other = narrowWith(oem.data(), oem.size(), c);
        OriginalComputerAnsiHigh[i] = other == '?' ? 0xfe : other;
        OriginalAtomUpper[i] = ansi[NtNls::half(ansi, 24) * 2 + 128 + i];
        OriginalComputerOemBytes[32 + i] = narrowWith(ansi.data(), ansi.size(), character(oem, 128 + i));
        if (i < 32) OriginalComputerOemBytes[i] = i;
    }
    for (unsigned i = 0; i < 256; ++i) OriginalGdiAnsiCharset[i] = i == 31 ? 0 : i == 183 ? 0x2219 : character(ansi, i);
    if (!file(system + "WINSRV.DLL", data)) return false;
    if (!ntPictures(data)) return invalid("WINSRV.DLL");
    ntConstants();
    if (!file(system + "WINMM.DLL", data)) return false;
    Reader sound{data};
    for (unsigned block : sound.peResourceIds(6)) {
        unsigned any = 0x409; size_t at = 0;
        const Bytes strings = sound.peResource(6, block, any);
        for (unsigned i = 0; i < 16 && at + 2 <= strings.size(); ++i) {
            const unsigned n = NtNls::half(strings, at); at += 2;
            std::string text;
            for (unsigned k = 0; k < n; ++k, at += 2) text.push_back(char(narrow(NtNls::half(strings, at))));
            if (n) OriginalMultimediaMessages.push_back({(block - 1) * 16 + i, keep(text)});
        }
    }
    if (OriginalMultimediaMessages.empty() || !sound.ok) return invalid("WINMM.DLL strings");
    if (!file(system + "COMCTL32.DLL", data)) return false;
    if (!propertySheets(data, language)) return invalid("COMCTL32.DLL");
    Bytes locale, crt;
    if (!file(system + "LOCALE.NLS", locale) || !file(system + "CRTDLL.DLL", crt)) return false;
    std::deque<Bytes> pages;
    const auto page = [&](unsigned number) -> const Bytes * {
        Bytes table;
        if (!read((system + "C_" + std::to_string(number) + ".NLS").c_str(), table)) return nullptr;
        identify(table);
        table = nls.page(table, false);
        if (table.empty()) return nullptr;
        pages.push_back(std::move(table));
        return &pages.back();
    };
    if (!loadLocale(ntLocales(locale), crt, page, "_pctype_dll")) return invalid("LOCALE.NLS / CRTDLL.DLL");
    for (const char *name : {"VGAFIX.FON", "SSERIFE.FON"})
        if (!file(std::string(WindowsVersion::Directory()) + "\\SYSTEM\\" + name, data)) return false;
    return true;
}
} // namespace HostWindowsData
