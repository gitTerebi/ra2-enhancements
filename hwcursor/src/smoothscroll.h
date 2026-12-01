#pragma once
#include <windows.h>
#include <stdlib.h>
#include "patchguard.h"
#include "scrollspeed.h"
#include "presentclock.h"

namespace SmoothScroll
{
    typedef void(__fastcall *SetTacticalPos_t)(void *self, void *unused, int *pos);

    static const BYTE kSetPosSig[5] = {0x83, 0xEC, 0x08, 0x56, 0x57};
    static const int kPosX = 0xD64;
    static const int kPosY = 0xD68;
    static const int kPanRate = 0xD8;

    static double g_freq;
    static LONGLONG g_last;
    static double g_ax, g_ay;
    static double g_velocity[2];
    static double g_deceleration;
    static double g_dt;
    static bool g_moved;

    inline bool Coasting()
    {
        return g_velocity[0] || g_velocity[1];
    }

    inline void Stop()
    {
        g_velocity[0] = g_velocity[1] = 0.0;
        g_ax = g_ay = 0.0;
    }

    inline bool Available(DWORD setPos)
    {
        return BytesAt(setPos, kSetPosSig, sizeof(kSetPosSig));
    }

    inline bool GameOwnsCamera(DWORD instance, DWORD inputLocked)
    {
        BYTE *tac = *(BYTE **)instance;
        return *(BYTE *)inputLocked || (tac && *(float *)(tac + kPanRate) != 0.0f);
    }

    inline void Tick(DWORD instance, DWORD setPos, DWORD inputLocked, LONGLONG target, const double drag[2],
                     bool mayStart)
    {
        g_moved = false;
        void *tac = *(void **)instance;
        if (!tac)
            return;

        if (g_freq == 0.0)
        {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            g_freq = (double)f.QuadPart;
            g_last = target;
            return;
        }
        double dt = (target - g_last) / g_freq;
        g_last = target;
        if (dt > 0.05)
            dt = 0.05;
        if (!Coasting() && PresentClock::g_period && dt > PresentClock::g_period / g_freq)
            dt = PresentClock::g_period / g_freq;

        // Raw dt, matching Vinifera scrollext_hooks.cpp:223 and OpenTS scroll.cpp:546
        g_dt = dt;

        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid != GetCurrentProcessId() || GameOwnsCamera(instance, inputLocked))
        {
            Stop();
            return;
        }

        if (!mayStart && !Coasting())
            return;

        int dx = 0, dy = 0;
        if (!(GetAsyncKeyState(VK_CONTROL) & 0x8000) && !(GetAsyncKeyState(VK_MENU) & 0x8000))
        {
            if (GetAsyncKeyState('A') & 0x8000) --dx;
            if (GetAsyncKeyState('D') & 0x8000) ++dx;
            if (GetAsyncKeyState('W') & 0x8000) --dy;
            if (GetAsyncKeyState('S') & 0x8000) ++dy;
        }

        double speed = ScrollSpeed::PixelsPerSecond();
        double axis = dx && dy ? speed * 0.70710678 : speed;
        double refresh = PresentClock::g_period * PresentClock::g_divisor / g_freq;
        if (refresh > 0.0)
        {
            double perRefresh = floor(axis * refresh + 0.5);
            axis = (perRefresh < 1.0 ? 1.0 : perRefresh) / refresh;
        }
        double wanted[2] = {dx * axis + drag[0], dy * axis + drag[1]};
        ScrollSpeed::EaseOut(g_velocity, wanted, g_deceleration, g_dt, refresh > 0.0 ? 1.0 / refresh : 0.0);
        if (!Coasting())
        {
            g_ax = 0.0;
            g_ay = 0.0;
            return;
        }

        g_ax += g_velocity[0] * g_dt;
        g_ay += g_velocity[1] * g_dt;

        int mx = (int)floor(g_ax + 0.5);
        int my = (int)floor(g_ay + 0.5);
        if (!mx && !my)
            return;

        g_ax -= mx;
        g_ay -= my;

        int pos[2];
        pos[0] = *(int *)((BYTE *)tac + kPosX) + mx;
        pos[1] = *(int *)((BYTE *)tac + kPosY) + my;
        ((SetTacticalPos_t)setPos)(tac, NULL, pos);
        g_moved = true;
    }
}
