// SPDX-License-Identifier: GPL-2.0-or-later
// The pictures a second of the 3D programs, for the title of the host's window
// (tools/neo98_host.cpp and tools/neo98_linux.cpp): with NEO98_FPS_OSD=1, or
// when the page "3D Tools" of the display properties asks for it.
#pragma once
#include "../src/gpu_backend.h"
#include <chrono>
#include <cstdlib>
class HostFpsTitle
{
    const bool always = getenv("NEO98_FPS_OSD") && atoi(getenv("NEO98_FPS_OSD")) > 0;
    std::chrono::steady_clock::time_point since{};
    unsigned counted = 0, shown = 0;
    bool running = false;

  public:
    // What the title shows; 0 while nothing draws.
    unsigned Shown() const { return shown; }
    // Once a turn of the host's loop; true when the title changes.
    bool Update(std::chrono::steady_clock::time_point now, unsigned presents, bool stands)
    {
        const unsigned before = shown;
        if (!always && !Gpu::preferences.frame_rate) stands = true;
        if (stands || !running)
        {
            shown = 0;
            running = !stands;
        }
        else
        {
            const auto passed = std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count();
            if (passed < 1000) return false;
            shown = unsigned(((presents - counted) * 1000ull + passed / 2) / passed);
        }
        since = now;
        counted = presents;
        return shown != before;
    }
};
