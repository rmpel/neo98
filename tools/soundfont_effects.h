// SPDX-License-Identifier: GPL-2.0-or-later
// The reverb and the chorus behind the instruments of a SoundFont
// (tools/host_soundfont.cpp). A channel sends a part of its sound to each of
// them with controllers 91 and 93, as on a General MIDI module.
//
// The reverb is the well-known one of Schroeder and Moorer with the lengths of
// Freeverb (Jezar, public domain): eight echoes with a soft top side by side,
// then four that make them dense, a little longer on the right. The chorus is
// one delay line read at two places that swing against each other.
#pragma once
#include "../src/sound.h"
#include <cmath>
#include <cstring>

namespace HostSoundFont
{
class Effects
{
    static constexpr unsigned Combs = 8, Passes = 4, Spread = 23;
    static constexpr unsigned CombLength[Combs] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
    static constexpr unsigned PassLength[Passes] = {556, 441, 341, 225};
    static constexpr unsigned PreDelay = 882;     // 20 ms until the walls answer
    static constexpr float Feedback = 0.88f, Damp = 0.25f;
    static constexpr float ReverbLevel = 0.019f; // the whole send: about 6 dB below the dry sound
    static constexpr float ChorusLevel = 0.7f;
    static constexpr unsigned ChorusLength = 1024; // a power of two
    static constexpr float ChorusDelay = 420, ChorusDepth = 120; // frames: 9.5 ms, 2.7 ms either way
    static constexpr float Quiet = 1e-5f;         // below half a step of 16 bits
    static constexpr unsigned Rest = 2 * (1617 + Spread) + PreDelay; // longer than any way through

    struct Comb { float line[1617 + Spread] = {}; unsigned at = 0; float low = 0; } combs[2][Combs];
    struct Pass { float line[556 + Spread] = {}; unsigned at = 0; } passes[2][Passes];
    float before[PreDelay] = {}, line[ChorusLength] = {};
    unsigned before_at = 0, line_at = 0;
    float bass = 0;                               // what the reverb leaves out: under 150 Hz it only booms
    float swing[2] = {0, 1};                      // sine and cosine of the chorus
    unsigned silent = Rest;                       // frames without sound, in or out

    float Side(unsigned side, float in)
    {
        const unsigned more = side ? Spread : 0;
        float out = 0;
        for (unsigned i = 0; i < Combs; ++i)
        {
            Comb &comb = combs[side][i];
            float &cell = comb.line[comb.at];
            out += cell;
            comb.low = cell + (comb.low - cell) * Damp;
            cell = in + comb.low * Feedback;
            if (++comb.at == CombLength[i] + more) comb.at = 0;
        }
        for (unsigned i = 0; i < Passes; ++i)
        {
            Pass &pass = passes[side][i];
            float &cell = pass.line[pass.at];
            const float late = cell;
            cell = out + late * 0.5f;
            out = late - out;
            if (++pass.at == PassLength[i] + more) pass.at = 0;
        }
        return out;
    }
    float Chorus(float delay) const
    {
        const unsigned whole = unsigned(delay);
        const float part = delay - float(whole);
        const float near = line[(line_at - whole) & (ChorusLength - 1)], far = line[(line_at - whole - 1) & (ChorusLength - 1)];
        return near + (far - near) * part;
    }

  public:
    // Adds the effects to `out`, stereo frames; the sends are mono.
    void Render(float *out, const float *reverb, const float *chorus, unsigned frames)
    {
        // Half a turn in a second.
        static const float turn = float(3.14159265358979 / Sound::OutputRate);
        for (unsigned i = 0; i < frames; ++i, out += 2)
        {
            if (std::fabs(reverb[i]) + std::fabs(chorus[i]) > Quiet) silent = 0;
            else if (silent >= Rest) continue;
            float &late = before[before_at];
            bass += (late - bass) * 0.0214f;
            const float in = (late - bass) * ReverbLevel;
            late = reverb[i];
            if (++before_at == PreDelay) before_at = 0;

            line[line_at &= ChorusLength - 1] = chorus[i];
            const float left = Side(0, in) + Chorus(ChorusDelay + ChorusDepth * swing[0]) * ChorusLevel;
            const float right = Side(1, in) + Chorus(ChorusDelay - ChorusDepth * swing[0]) * ChorusLevel;
            ++line_at;
            swing[0] += swing[1] * turn;
            swing[1] -= swing[0] * turn;
            out[0] += left;
            out[1] += right;
            if (std::fabs(left) + std::fabs(right) > Quiet) silent = 0;
            // The rest of an echo never ends by itself, and numbers that small
            // are slow on some processors.
            else if (++silent == Rest) *this = Effects{};
        }
    }
};
} // namespace HostSoundFont
