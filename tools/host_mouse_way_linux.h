// SPDX-License-Identifier: GPL-2.0-or-later
// The way the hand moved the mouse, of the Linux host (tools/neo98_linux.cpp).
//
// A program that turns its view with the mouse puts the pointer back to the
// middle after every frame (SetCursorPos), and the host moves the pointer of
// the window there. Movements the hand made before that are still on their way
// then, with their old places. SDL measures every place from the one before,
// and takes the new place for that as soon as it asks for the warp: the
// movements on their way led there and back again, once more with the warp
// itself. The view jerked, and a third of the way was missing.
//
// So a warp goes to the X server between two messages to the window itself.
// They come back in the row of the events, in front of and behind what the
// warp made, and every movement gets the way the hand went.
#pragma once
#include <SDL.h>
#include <SDL_syswm.h>
namespace LinuxHost
{
// The mouse of the input script (hand=, press=, release=) in SDL's events.
constexpr Uint32 ScriptMouse = 0x5c51;
class MouseWay
{
    SDL_Window *canvas = nullptr;
    Display *display = nullptr;
    unsigned long window = 0, mark = 0;
    int at_x = 0, at_y = 0;       // the pointer as of the last event
    int warp_x = 0, warp_y = 0;   // where the warp goes the events are at
    bool known = false;
    bool heard = false;           // SDL hands out the X events; without them its own way stands
    bool asking = false;          // SDL makes an event of its own of a warp
    bool within = false;          // between the two messages of a warp
    bool made = false, told = false; // there: an X event of the pointer, and SDL's of it
    static bool Pointer(const XEvent &event)
    {
        constexpr int Motion = 6, Leave = 8; // XI_Motion and XI_Leave of the input extension
        return event.type == MotionNotify || event.type == EnterNotify || event.type == LeaveNotify ||
               (event.type == GenericEvent && event.xcookie.evtype >= Motion && event.xcookie.evtype <= Leave);
    }
    void Seen(const XEvent &event)
    {
        if (within && Pointer(event)) made = true;
        if (event.type != ClientMessage || event.xclient.message_type != mark) return;
        const long *data = event.xclient.data.l;
        if (data[0])
        {
            within = true;
            made = told = false;
            warp_x = int(data[1]);
            warp_y = int(data[2]);
            return;
        }
        // SDL says nothing of a place it knows already. Without an X event
        // the pointer has not moved: it was there, or XWayland let it stay.
        if (within && made && !told) At(warp_x, warp_y);
        within = false;
    }
    void At(int x, int y)
    {
        at_x = x;
        at_y = y;
        known = true;
    }
    void Measure(SDL_MouseMotionEvent &event)
    {
        const bool warp = within && event.x == warp_x && event.y == warp_y;
        const bool hand = known && !asking && !warp;
        event.xrel = hand ? event.x - at_x : 0;
        event.yrel = hand ? event.y - at_y : 0;
        if (asking) return;
        told = true;
        At(event.x, event.y);
    }
    static int SDLCALL Filter(void *context, SDL_Event *event)
    {
        auto &way = *static_cast<MouseWay *>(context);
        if (event->type == SDL_SYSWMEVENT)
        {
            const auto *message = event->syswm.msg;
            if (way.display && message && message->subsystem == SDL_SYSWM_X11)
            {
                way.heard = true;
                way.Seen(message->msg.x11.event);
            }
            return 0;
        }
        if (event->type == SDL_MOUSEMOTION && way.heard && event->motion.which != ScriptMouse &&
            event->motion.windowID == SDL_GetWindowID(way.canvas))
            way.Measure(event->motion);
        return 1;
    }
    void Mark(long begin, int x, int y)
    {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.window = window;
        event.xclient.message_type = mark;
        event.xclient.format = 32;
        event.xclient.data.l[0] = begin;
        event.xclient.data.l[1] = x;
        event.xclient.data.l[2] = y;
        XSendEvent(display, window, 0, 0, &event);
    }

  public:
    // Right after SDL_Init: setting a filter throws the waiting events away.
    // It sees an event before the renderer scales it to the canvas.
    MouseWay()
    {
        const char *driver = SDL_GetCurrentVideoDriver();
        if (!driver || SDL_strcmp(driver, "x11")) return;
        SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
        SDL_SetEventFilter(Filter, this);
    }
    MouseWay(const MouseWay &) = delete;
    ~MouseWay() { SDL_SetEventFilter(nullptr, nullptr); }
    void Attach(SDL_Window *of)
    {
        canvas = of;
        SDL_SysWMinfo info{};
        SDL_VERSION(&info.version);
        if (!SDL_GetWindowWMInfo(of, &info) || info.subsystem != SDL_SYSWM_X11 ||
            SDL_GetEventState(SDL_SYSWMEVENT) != SDL_ENABLE)
            return;
        window = info.info.x11.window;
        mark = XInternAtom(info.info.x11.display, "NEO98_MOUSE_WAY", 0);
        display = info.info.x11.display;
    }
    // Moves the pointer of the canvas. No hand did, so it has no way.
    void Warp(int to_x, int to_y)
    {
        if (display) Mark(1, to_x, to_y);
        asking = true;
        SDL_WarpMouseInWindow(canvas, to_x, to_y);
        asking = false;
        if (!display) return;
        Mark(0, to_x, to_y);
        XFlush(display);
    }
};
}
