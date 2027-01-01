// SPDX-License-Identifier: GPL-2.0-or-later
// The Roland SC-55 of Machine > MIDI instruments: Nuked-SC55, which the pinned
// tree of DOSBox Pure carries, runs the firmware of the ROM files.
//
// There is one module, as on a PC with a cable to it: everything that plays
// shares its sixteen channels. Its sound comes out of one synthesizer at a
// time, the one that plays; the others are silent and their notes are heard
// there. The DOS core has an SC-55 of its own (docs/DOS-MIDI.md).
#include "host_sc55.h"
#include "../src/sound.h"
#include "../src/sound_synth.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <vector>
#include <stdint.h>
#include <string.h>

// Its names are short and many, so they stay in here. The headers it includes
// are the two above.
namespace Nuked
{
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsometimes-uninitialized"
#pragma GCC diagnostic ignored "-Wparentheses"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#include "../third_party/dosbox-pure/src/hardware/nukedsc55.cpp"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
} // namespace Nuked

namespace HostSc55
{
namespace
{
using U = unsigned;
using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;

// The files of a module, named as for the DOS programs (docs/DOS-MIDI.md).
struct Roms
{
    enum { Rom1, Rom2, Sm, Wave1, Wave2, Wave3, Count };
    Bytes data[Count];
    bool mk1 = false, cm300 = false, scb55 = false;
};
constexpr const char *Needed = "An SC-55 needs the files SC55_ROM1.BIN, SC55_ROM2.BIN and SC55_WAVEROM1.BIN to SC55_WAVEROM3.BIN in one folder, "
                               "an SC-55mkII SC55_ROM_SM.BIN in place of the last one.";

std::string Small(std::string text)
{
    for (char &c : text)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return text;
}
bool Ends(const std::string &text, const char *end)
{
    const size_t length = strlen(end);
    return text.size() >= length && !text.compare(text.size() - length, length, end);
}
Bytes Read(const std::string &path)
{
    Bytes out;
    std::error_code bad;
    const auto size = std::filesystem::file_size(path, bad);
    if (bad || !size || size > 0x200000) return out;
    FILE *in = fopen(path.c_str(), "rb");
    if (!in) return out;
    out.resize(size_t(size));
    if (fread(out.data(), 1, out.size(), in) != out.size()) out.clear();
    fclose(in);
    return out;
}
// The sizes say whether a set is complete, byte 67 of ROM 1 which module it is
// of: the rules of the DOS core (midi_sc55.h).
bool Complete(Roms &roms)
{
    const auto size = [&](U which) { return roms.data[which].size(); };
    if (size(Roms::Rom1) != 0x8000 || (size(Roms::Rom2) != 0x40000 && size(Roms::Rom2) != 0x80000)) return false;
    const U kind = roms.data[Roms::Rom1][67];
    if (kind == 0x7b) return false; // a JV-880 is no General MIDI module
    roms.mk1 = kind == 0x50 || kind == 0x74;
    roms.cm300 = kind == 0x74;
    roms.scb55 = !roms.mk1 && kind != 0x12;
    if (roms.mk1)
        return size(Roms::Rom2) == 0x40000 && size(Roms::Wave1) == 0x100000 && size(Roms::Wave2) == 0x100000 && size(Roms::Wave3) == 0x100000;
    if (size(Roms::Wave1) != 0x200000) return false;
    if (roms.scb55) return size(Roms::Wave2) == 0 || size(Roms::Wave2) == 0x100000;
    return size(Roms::Sm) == 0x1000 && size(Roms::Wave2) == 0x100000;
}
bool Find(const std::string &path, Roms &roms)
{
    std::error_code bad;
    const std::filesystem::path chosen(path);
    const auto folder = std::filesystem::is_directory(chosen, bad) ? chosen : chosen.parent_path();
    std::map<std::string, std::string> files; // the small name, the path
    for (std::filesystem::directory_iterator at(folder, bad), end; !bad && at != end; at.increment(bad))
        files[Small(at->path().filename().string())] = at->path().string();
    const std::string wanted = Small(chosen.filename().string());
    for (int pass = 0; pass < 2; ++pass) // the chosen file's set before another one
        for (const auto &file : files)
        {
            if (!Ends(file.first, "rom1.bin") || Ends(file.first, "waverom1.bin")) continue;
            const std::string start = file.first.substr(0, file.first.size() - 8);
            if (!pass && (wanted.empty() || wanted.compare(0, file.first.size(), file.first))) continue;
            Roms found;
            static const struct { const char *name; U which; } names[] = {{"rom1", Roms::Rom1}, {"rom2", Roms::Rom2}, {"rom2_st", Roms::Rom2},
                {"rom_sm", Roms::Sm}, {"waverom1", Roms::Wave1}, {"waverom2", Roms::Wave2}, {"waverom3", Roms::Wave3}};
            for (const auto &name : names)
                if (const auto there = files.find(start + name.name + ".bin"); there != files.end() && found.data[name.which].empty())
                    found.data[name.which] = Read(there->second);
            if (!Complete(found)) continue;
            roms = std::move(found);
            return true;
        }
    return false;
}

// From the rate of the module to that of the mixer: a sine cut off after
// sixteen samples, at 256 places between two of them.
class Resampler
{
    static constexpr U Taps = 16, Places = 256;
    float table[Places + 1][Taps];
    float line[2][2 * Taps] = {};
    double step = 1, place = 1;
    U at = 0;

  public:
    Resampler()
    {
        constexpr double pi = 3.14159265358979, pass = 0.92; // of half the module's rate
        for (U i = 0; i <= Places; ++i)
        {
            double sum = 0;
            for (U k = 0; k < Taps; ++k)
            {
                const double x = double(k) - (Taps / 2 - 1) - double(i) / Places, w = x / (Taps / 2);
                const double window = std::fabs(w) >= 1 ? 0 : 0.42 + 0.5 * std::cos(pi * w) + 0.08 * std::cos(2 * pi * w);
                table[i][k] = float((x == 0 ? pass : std::sin(pi * pass * x) / (pi * x)) * window);
                sum += table[i][k];
            }
            for (float &value : table[i]) value = float(value / sum);
        }
    }
    void Start(double rate)
    {
        memset(line, 0, sizeof line);
        step = rate / Sound::OutputRate;
        place = 1;
        at = 0;
    }
    template <typename Next> void Frame(float &left, float &right, Next next)
    {
        for (; place >= 1; place -= 1)
        {
            float in[2];
            next(in);
            for (U side = 0; side < 2; ++side) line[side][at] = line[side][at + Taps] = in[side];
            at = (at + 1) % Taps;
        }
        const double fine = place * Places;
        const U low = U(fine);
        const float part = float(fine - low);
        float out[2] = {};
        for (U k = 0; k < Taps; ++k)
        {
            const float weight = table[low][k] + (table[low + 1][k] - table[low][k]) * part;
            out[0] += line[0][at + k] * weight;
            out[1] += line[1][at + k] * weight;
        }
        left = out[0];
        right = out[1];
        place += step;
    }
};

struct Player;
struct Device
{
    std::mutex lock;
    bool on = false;
    U players = 0;
    Resampler resampler;
    short made[2 * 64];
    U made_at = 64;
    float still[2] = {}; // the constant part of its output, which a module's sockets do not let out
    // What the channels of the module stand at, so that a synthesizer that
    // introduces itself does not repeat it: 31250 bits a second are few.
    // -1 is not known. 128 is the program, 129 the pitch wheel.
    int state[Sound::MidiChannels][130];
    bool used = false; // it has heard something since its last reset
    Player *speaks = nullptr;
    // The cable: the firmware misses a note end now and then when the bytes
    // come faster than MIDI sends them, and the emulator would take them at
    // twice that.
    std::deque<unsigned char> cable;
    double rate = 32000, due = 0;
    Clock::time_point spoke, played;

    void Send(const unsigned char *bytes, U length)
    {
        used = true;
        cable.insert(cable.end(), bytes, bytes + length);
    }
    void Forget()
    {
        for (auto &channel : state)
            for (int &value : channel) value = -1;
    }
    void Reset()
    {
        static const unsigned char gs[] = {0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, 0x41, 0xf7};
        Send(gs, sizeof gs);
        Forget();
        for (auto &channel : state)
        {
            channel[0] = channel[32] = channel[64] = channel[128] = 0;
            channel[7] = 100;
            channel[10] = 64;
            channel[11] = 127;
            channel[129] = 8192;
        }
    }
    void Next(float *out)
    {
        if (made_at == 64)
        {
            for (due += 64 * 3125 / rate; due >= 1 && !cable.empty(); due -= 1)
            {
                Nuked::MCU_PostUART(cable.front());
                cable.pop_front();
            }
            if (cable.empty() && due > 1) due = 1;
            Nuked::NUKEDSC55_Render(made, 2 * 64);
            made_at = 0;
        }
        for (U side = 0; side < 2; ++side)
        {
            const float value = made[2 * made_at + side];
            still[side] += (value - still[side]) * 0.001f;
            out[side] = value - still[side];
        }
        ++made_at;
    }
    // Lets it run without anybody listening.
    void Skip(double seconds)
    {
        float gone[2];
        for (U i = U(seconds * 32000); i; --i) Next(gone);
    }
    void Start(Roms &roms)
    {
        const auto at = [&](U which) { return roms.data[which].empty() ? nullptr : roms.data[which].data(); };
        rate = Nuked::NUKEDSC55_Init(roms.mk1, roms.cm300, false, roms.scb55, false, at(Roms::Rom1), at(Roms::Rom2),
                                             int(roms.data[Roms::Rom2].size()), at(Roms::Sm), at(Roms::Wave1), at(Roms::Wave2), at(Roms::Wave3));
        resampler.Start(rate);
        made_at = 64;
        cable.clear();
        on = true;
        Reset();
        Nuked::NUKEDSC55_Render(made, 2 * 64);
        still[0] = made[0];
        still[1] = made[1];
        Skip(0.3);
        used = false;
    }
};
// It outlives the synthesizers, which are static themselves.
Device &TheModule()
{
    static Device *module = new Device;
    return *module;
}

struct Player final : Sound::Instruments
{
    // A module is made for a quiet socket, a program for a full scale: this is
    // about as loud as a SoundFont.
    static constexpr float Level = 2.5f;
    // How often a key is down: a song may play one key twice at once, and the
    // module wants an end for each.
    unsigned char held[Sound::MidiChannels][128] = {};
    bool loud = false;

    Player()
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        if (!module.players++ && module.used && module.on)
        {
            // What the last one left behind: its settings and its echo.
            module.Reset();
            module.Skip(0.2);
            module.used = false;
        }
    }
    ~Player() override
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        Quiet(module);
        if (module.speaks == this) module.speaks = nullptr;
        --module.players;
    }
    void Quiet(Device &module)
    {
        for (U channel = 0; channel < Sound::MidiChannels; ++channel)
            for (U key = 0; key < 128; ++key)
                for (; held[channel][key]; --held[channel][key])
                {
                    const unsigned char off[] = {(unsigned char)(0x80 | channel), (unsigned char)key, 64};
                    module.Send(off, sizeof off);
                }
    }
    void Message(U status, U data1, U data2) override
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        const U channel = status & 0xf, kind = status & 0xf0;
        unsigned char &down = held[channel][data1 & 127];
        int *state = module.state[channel];
        const auto known = [](int &place, int value) { const bool same = place == value; place = value; return same; };
        switch (kind)
        {
        case 0x80: down -= down != 0; break;
        case 0x90:
            if (!data2) { down -= down != 0; break; }
            down += down != 255;
            Speak(module);
            break;
        case 0xb0:
            if (data1 == 0 || data1 == 32)
            {
                // A bank counts with the next program, also with the same one.
                if (known(state[data1], int(data2))) return;
                state[128] = -1;
            }
            else if (data1 == 7 || data1 == 10 || data1 == 11 || data1 == 64)
            {
                if (known(state[data1], int(data2))) return;
            }
            else if (data1 == 121) { state[11] = 127; state[64] = 0; state[129] = 8192; }
            break;
        case 0xc0:
            if (known(state[128], int(data1))) return;
            break;
        case 0xe0:
            if (known(state[129], int(data2 << 7 | data1))) return;
            break;
        default: break;
        }
        const unsigned char bytes[] = {(unsigned char)status, (unsigned char)data1, (unsigned char)data2};
        module.Send(bytes, kind == 0xc0 || kind == 0xd0 ? 2 : 3);
    }
    bool Module() const override { return true; }
    void SystemExclusive(const unsigned char *bytes, U length, bool reset) override
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        // The first SC-55 does not know the reset of General MIDI, and its own
        // one does the same.
        if (reset) { memset(held, 0, sizeof held); module.Reset(); return; }
        module.Send(bytes, length);
        module.Forget(); // it may set anything
    }
    void AllNotesOff() override
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        Quiet(module);
        for (U channel = 0; channel < Sound::MidiChannels; ++channel)
            if (module.state[channel][64] > 0)
            {
                const unsigned char up[] = {(unsigned char)(0xb0 | channel), 64, 0};
                module.Send(up, sizeof up);
                module.state[channel][64] = 0;
            }
    }
    // The sound moves to the one that plays when the other has been silent for
    // a while, or is not listened to any more.
    void Speak(Device &module)
    {
        const auto now = Clock::now();
        if (module.speaks != this && (!module.speaks || now - module.played > std::chrono::seconds(2) || now - module.spoke > std::chrono::milliseconds(200)))
            module.speaks = this;
        if (module.speaks == this) module.played = now;
    }
    void Render(short *out, U frames) override
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        const auto now = Clock::now();
        if (!module.speaks || (module.speaks != this && now - module.spoke > std::chrono::milliseconds(200))) module.speaks = this;
        loud = false;
        if (module.speaks != this || !module.on)
        {
            memset(out, 0, size_t(frames) * 2 * sizeof *out);
            return;
        }
        module.spoke = now;
        for (; frames; --frames)
        {
            float sides[2];
            module.resampler.Frame(sides[0], sides[1], [&](float *in) { module.Next(in); });
            for (const float side : sides)
            {
                const float value = side * Level;
                if (std::fabs(value) > 16) loud = true;
                *out++ = short(value < -32768.0f ? -32768.0f : value > 32767.0f ? 32767.0f : value);
            }
        }
    }
    bool Sounding() const override
    {
        for (const auto &channel : held)
            for (const unsigned char key : channel)
                if (key) return true;
        return loud;
    }
};
Sound::Instruments *Create() { return new Player; }
} // namespace

bool Means(const std::string &path)
{
    std::error_code bad;
    return Ends(Small(path), ".bin") || std::filesystem::is_directory(path, bad);
}
bool Choose(const std::string &path, std::string &error)
{
    error.clear();
    Roms roms;
    if (!Find(path, roms)) { error = Needed; return false; }
    {
        auto &module = TheModule();
        std::lock_guard<std::mutex> hold(module.lock);
        module.Start(roms);
    }
    Sound::SetInstruments(Create);
    return true;
}
} // namespace HostSc55
