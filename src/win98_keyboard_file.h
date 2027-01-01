// SPDX-License-Identifier: GPL-2.0-or-later
// A keyboard layout file of Windows 98 (KBDSW.KBD, KBDUK.KBD and so on in
// C:\WINDOWS\SYSTEM), read into the form KEYBOARD.DRV's translation works
// with (src/win98_keyboard_translate.h, which describes the record). The
// file starts with a header of 28 bytes: 5344h, the language, two numbers of
// the variant and at +8 the offset of the record. All offsets of the record
// count from its start. The composition table is a count, the pairs of dead key
// and base character, and behind all of them the results.
#pragma once
#include "win98_keyboard_translate.h"
#include <cstring>
#include <utility>
#include <vector>
namespace Win98KeyboardTranslate
{
struct LayoutFile
{
    static constexpr unsigned MaxStates = 16;
    std::vector<unsigned char> bytes;
    Shift states[MaxStates] = {};
    std::vector<Compose> compositions;
    unsigned char scans[128] = {}; // the virtual key of each scan code, 0 for a key the layout has nothing for
    Layout layout{};

    LayoutFile() = default;
    LayoutFile(const LayoutFile &) = delete; // `layout` points into the object
    LayoutFile &operator=(const LayoutFile &) = delete;

    // False when the bytes are no layout this translation can go by; the
    // object is of no use then.
    bool Read(std::vector<unsigned char> data)
    {
        bytes = std::move(data);
        const size_t size = bytes.size();
        if (size < 28 || Word(0) != 0x5344) return false;
        const size_t record = Word(8);
        const auto field = [&](unsigned offset) { return unsigned(Word(record + offset)); };
        // A list of `count` bytes the field at `offset` points at.
        const auto list = [&](unsigned at, size_t count) -> const unsigned char * {
            return record + at + count <= size ? bytes.data() + record + at : nullptr;
        };
        if (record + 0x26 > size) return false;

        // ALT, SHIFT and CONTROL by bit 80h of their key state; the Swiss
        // and Czech files have Caps Lock by its toggle bit as the fourth.
        static const unsigned char modifiers[8] = {0x12, 0x80, 0x10, 0x80, 0x11, 0x80, 0x14, 0x01};
        const unsigned modifier_count = field(0x02);
        const unsigned char *modifier = list(field(0x0a), size_t(modifier_count) * 2);
        if ((modifier_count != 3 && modifier_count != 4) || !modifier || memcmp(modifier, modifiers, size_t(modifier_count) * 2))
            return false;

        const unsigned count = field(0x04) + 1;
        const unsigned char *masks = list(field(0x0c), count - 1), *counts = list(field(0x12), count),
                            *results = list(field(0x14), count);
        if (count > MaxStates || !masks || !counts || !results || !list(field(0x0e), size_t(count) * 2) ||
            !list(field(0x10), size_t(count) * 2))
            return false;
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned char *characters = list(field(field(0x0e) + i * 2), counts[i]);
            const unsigned char *keys = list(field(field(0x10) + i * 2), counts[i]);
            if (!characters || !keys) return false;
            states[i] = {keys, characters, counts[i], i ? masks[i - 1] : (unsigned char)0, results[i]};
        }

        const unsigned scan_count = field(0x1a);
        const unsigned char *codes = list(field(0x16), scan_count), *virtual_keys = list(field(0x18), scan_count);
        if (!scan_count || !codes || !virtual_keys) return false;
        for (unsigned i = 0; i < scan_count; ++i)
            if (codes[i] < sizeof scans) scans[codes[i]] = virtual_keys[i];

        const unsigned flags = field(0x00), deads = field(0x06);
        const unsigned char *dead = deads ? list(field(0x1e), size_t(deads) * (flags & FlagWideDeadKeys ? 4 : 1)) : nullptr;
        if (deads > 255 || (deads && !dead)) return false;
        compositions.clear();
        if (const unsigned at = field(0x20))
        {
            if (!list(at, 2)) return false;
            const unsigned pairs = field(at);
            const unsigned char *pair = list(at + 2, size_t(pairs) * 2);
            if (!pair) return false;
            // KBDTUQ.KBD ends a byte before its last result.
            for (unsigned i = 0; i < pairs; ++i)
                if (const unsigned char *result = list(at + 2 + pairs * 2 + i, 1)) compositions.push_back({pair[i * 2], pair[i * 2 + 1], *result});
        }
        const unsigned char *caps = list(field(0x24), 32);
        if (!caps) return false;

        layout.language = Word(2);
        layout.flags = flags;
        layout.states = (unsigned char)count;
        layout.state = states;
        layout.caps = caps;
        layout.dead = dead;
        layout.deads = (unsigned char)deads;
        layout.compose = compositions.data();
        layout.composes = (unsigned short)compositions.size();
        layout.scans = scans;
        layout.caps_state = modifier_count == 4;
        return true;
    }

  private:
    unsigned short Word(size_t at) const
    {
        return at + 2 <= bytes.size() ? (unsigned short)(bytes[at] | bytes[at + 1] << 8) : 0;
    }
};
} // namespace Win98KeyboardTranslate
