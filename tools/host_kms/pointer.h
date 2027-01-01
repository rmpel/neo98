// SPDX-License-Identifier: GPL-2.0-or-later
// The pointer of the KMS host (tools/neo98_kms.cpp). Include it after
// src/x86_app.h, as that host does.
#pragma once
#include <algorithm>
namespace HostKms
{
// There is no window system with a pointer of its own here: the guest's is the
// only one. So a movement begins where the guest has its pointer now, also
// after a SetCursorPos. A game that puts the pointer back to the middle after
// every movement then reads what the hand moved, and never meets the edge of
// the screen.
class Pointer
{
    // What is left below a pixel and below a mickey.
    double rest_x = 0, rest_y = 0, raw_x = 0, raw_y = 0;
    bool moved = false;
    static int Whole(double &rest)
    {
        const int whole = int(rest);
        rest -= whole;
        return whole;
    }

  public:
    unsigned buttons = 0;
    // dx and dy in pixels of the guest; mickeys_x and mickeys_y as the mouse
    // counted them, for DirectInput, which sees them also at the edge.
    void Move(X86::Application &app, double dx, double dy, double mickeys_x, double mickeys_y)
    {
        rest_x += dx;
        rest_y += dy;
        raw_x += mickeys_x;
        raw_y += mickeys_y;
        const int x = Whole(rest_x), y = Whole(rest_y);
        const Gdi::POINT motion{Whole(raw_x), Whole(raw_y)};
        if (!x && !y && !motion.x && !motion.y) return;
        int width = 0, height = 0, depth = 0;
        User::ScreenMode(width, height, depth);
        Gdi::POINT at{};
        User::CursorPosition(&at);
        // Nothing has placed it yet: it starts in the middle.
        if (!at.x && !at.y && !moved) at = {width / 2, height / 2};
        moved = true;
        app.MouseButtons(std::clamp(int(at.x) + x, 0, std::max(width - 1, 0)),
                         std::clamp(int(at.y) + y, 0, std::max(height - 1, 0)), buttons, &motion);
    }
    // A press is where the guest's pointer stands, without movement.
    void Press(X86::Application &app, unsigned held)
    {
        buttons = held;
        Gdi::POINT at{};
        User::CursorPosition(&at);
        const Gdi::POINT motion{};
        app.MouseButtons(at.x, at.y, buttons, &motion);
    }
    // A finger or a tablet names the point itself.
    void Place(X86::Application &app, int x, int y)
    {
        rest_x = rest_y = raw_x = raw_y = 0;
        moved = true;
        app.MouseButtons(x, y, buttons);
    }
};
}
