// SPDX-License-Identifier: GPL-2.0-or-later
// tools/host_fps_title.h: what the title shows over a program's life, and the
// other settings of the page "3D Tools" (Gpu::preferences).
#include "host_fps_title.h"
#include <cassert>
#include <cstdio>
int main()
{
    using Ms = std::chrono::milliseconds;
    const auto start = std::chrono::steady_clock::time_point{} + std::chrono::hours(1);
    setenv("NEO98_FPS_OSD", "1", 1);
    HostFpsTitle title;
    // The pictures before the first look do not count.
    assert(!title.Update(start, 500, false) && !title.Shown());
    assert(!title.Update(start + Ms(999), 560, false) && !title.Shown());
    assert(title.Update(start + Ms(1000), 560, false) && title.Shown() == 60);
    // A turn of the loop that comes late: per second, not per turn.
    assert(title.Update(start + Ms(3000), 620, false) && title.Shown() == 30);
    // The machine stands: nothing is shown, and that time does not count.
    assert(title.Update(start + Ms(3100), 620, true) && !title.Shown());
    assert(!title.Update(start + Ms(9000), 620, true));
    assert(!title.Update(start + Ms(9100), 620, false));
    assert(title.Update(start + Ms(10100), 645, false) && title.Shown() == 25);
    // The program ends; the counter may wrap around.
    assert(title.Update(start + Ms(11100), 645, false) && !title.Shown());
    HostFpsTitle late;
    late.Update(start, 0xfffffff0u, false);
    assert(late.Update(start + Ms(1000), 0x10u, false) && late.Shown() == 32);
    unsetenv("NEO98_FPS_OSD");
    HostFpsTitle off;
    off.Update(start, 0, false);
    assert(!off.Update(start + Ms(1000), 60, false) && !off.Shown());
    // The page "3D Tools" of the display properties switches it at any time.
    Gpu::preferences.frame_rate = true;
    assert(!off.Update(start + Ms(2000), 100, false));
    assert(off.Update(start + Ms(3000), 150, false) && off.Shown() == 50);
    Gpu::preferences.frame_rate = false;
    assert(off.Update(start + Ms(3001), 150, false) && !off.Shown());
    // Its texture filter: only for what a program filters in every direction
    // and between the levels, and never below what the program asks for.
    assert(Gpu::Anisotropy(2, 2, 3, 1) == 1 && Gpu::Anisotropy(2, 3, 2, 4) == 4 && Gpu::Anisotropy(2, 3, 2, 99) == 16 && Gpu::Anisotropy(5, 2, 1, 0) == 1);
    Gpu::preferences.anisotropy = 8;
    assert(Gpu::Anisotropy(2, 2, 3, 1) == 8 && Gpu::Anisotropy(2, 3, 2, 16) == 16);
    assert(Gpu::Anisotropy(1, 2, 3, 1) == 1 && Gpu::Anisotropy(2, 1, 3, 1) == 1 && Gpu::Anisotropy(2, 2, 1, 1) == 1);
    puts("HOST FPS TITLE PASS");
}
