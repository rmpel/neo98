// SPDX-License-Identifier: GPL-2.0-or-later
// A Roland SC-55 for all MIDI music (src/sound_synth.h), from the ROM files of
// a module the person owns. tools/host_soundfont.h chooses it by its path.
#pragma once
#include <string>
namespace HostSc55
{
// Whether a choice of Machine > MIDI instruments means a module and no
// SoundFont: a folder, or a .bin file in it.
bool Means(const std::string &path);
// Starts the module with the ROM files there and plays all MIDI on it. False,
// with a sentence for the person in `error` and nothing changed, without them.
bool Choose(const std::string &path, std::string &error);
} // namespace HostSc55
