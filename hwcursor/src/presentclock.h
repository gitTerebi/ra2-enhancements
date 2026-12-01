#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <string.h>

namespace PresentClock
{
    static const double kUploadPhaseAfterVBlank = 0.30;

    static LONGLONG g_freq;
    static LONGLONG g_period;
    static LONGLONG g_anchor;
    static LONGLONG g_refreshedAt;
    static LONGLONG g_renderedTarget;
    static HRESULT(WINAPI *g_getTiming)(HWND, DWM_TIMING_INFO *);
    static bool g_monitorChecked;
    static bool g_fixedPeriod;

    inline LONGLONG Now()
    {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return now.QuadPart;
    }

    inline void CheckMonitor()
    {
        HWND wnd = GetForegroundWindow();
        DWORD pid = 0;
        GetWindowThreadProcessId(wnd, &pid);
        if (pid != GetCurrentProcessId())
            return;
        g_monitorChecked = true;
        MONITORINFOEXA info;
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoA(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &info) ||
            (info.dwFlags & MONITORINFOF_PRIMARY))
            return;
        DEVMODEA mode = {};
        mode.dmSize = sizeof(mode);
        if (!EnumDisplaySettingsA(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) || mode.dmDisplayFrequency <= 1)
            return;
        g_period = g_freq / mode.dmDisplayFrequency;
        g_fixedPeriod = true;
    }

    inline void Refresh(LONGLONG now)
    {
        if (!g_freq)
        {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            g_freq = f.QuadPart;
            g_period = g_freq / 240;
            g_anchor = now;
            HMODULE dwm = LoadLibraryA("dwmapi.dll");
            if (dwm)
                g_getTiming = (HRESULT(WINAPI *)(HWND, DWM_TIMING_INFO *))GetProcAddress(dwm, "DwmGetCompositionTimingInfo");
        }
        if (g_refreshedAt && now - g_refreshedAt < g_freq / 4)
            return;
        g_refreshedAt = now;
        if (!g_monitorChecked)
            CheckMonitor();
        if (g_fixedPeriod || !g_getTiming)
            return;
        DWM_TIMING_INFO info = {0};
        info.cbSize = sizeof(info);
        if (FAILED(g_getTiming(NULL, &info)) || !info.qpcRefreshPeriod || !info.qpcVBlank)
            return;
        g_period = (LONGLONG)info.qpcRefreshPeriod;
        g_anchor = (LONGLONG)info.qpcVBlank + (LONGLONG)(g_period * kUploadPhaseAfterVBlank);
    }

    inline LONGLONG Target(LONGLONG now)
    {
        Refresh(now);
        LONGLONG offset = (now - g_anchor) % g_period;
        if (offset < 0)
            offset += g_period;
        return now - offset + g_period;
    }

    static const int kCostSamples = 32;
    static const int kMaxDivisor = 8;
    static LONGLONG g_costs[kCostSamples];
    static int g_costCount;
    static int g_costNext;
    static int g_divisor = 1;
    static int g_maxFps;
    static LONGLONG g_fasterSince;
    static LONGLONG g_renderBudget;

    struct CostMedian
    {
        LONGLONG samples[kCostSamples];
        int count;
        int next;
        LONGLONG value;
    };

    static CostMedian g_tickCost;
    static CostMedian g_freshCost;
    static CostMedian g_tickFreshCost;
    static CostMedian g_reuseCost;
    static CostMedian g_logicTailCost;

    inline LONGLONG Upload()
    {
        return (LONGLONG)(g_period * kUploadPhaseAfterVBlank);
    }

    inline LONGLONG Percentile(const LONGLONG *samples, int count, int num, int den)
    {
        LONGLONG sorted[kCostSamples];
        memcpy(sorted, samples, sizeof(LONGLONG) * count);
        for (int i = 1; i < count; ++i)
            for (int j = i; j > 0 && sorted[j - 1] > sorted[j]; --j)
            {
                LONGLONG t = sorted[j];
                sorted[j] = sorted[j - 1];
                sorted[j - 1] = t;
            }
        return sorted[count * num / den];
    }

    inline void AddCost(CostMedian &m, LONGLONG cost)
    {
        m.samples[m.next] = cost;
        m.next = (m.next + 1) % kCostSamples;
        if (m.count < kCostSamples)
            ++m.count;
        if (m.count >= 8)
            m.value = Percentile(m.samples, m.count, 1, 2);
    }

    inline int MinDivisor()
    {
        if (g_maxFps <= 0 || !g_period)
            return 1;
        int divisor = (int)((double)g_freq / g_period / g_maxFps + 0.95);
        if (divisor < 1)
            return 1;
        return divisor > kMaxDivisor ? kMaxDivisor : divisor;
    }

    inline void RecordCost(LONGLONG cost, LONGLONG now)
    {
        int floor = MinDivisor();
        if (g_divisor < floor)
            g_divisor = floor;
        g_costs[g_costNext] = cost;
        g_costNext = (g_costNext + 1) % kCostSamples;
        if (g_costCount < kCostSamples)
            ++g_costCount;
        if (g_costCount < 8 || !g_period)
            return;

        LONGLONG typical = Percentile(g_costs, g_costCount, 1, 2) + g_freq / 2000;
        g_renderBudget = typical * 3 / 2;
        LONGLONG need = typical;
        if (g_tickFreshCost.count >= 8)
        {
            LONGLONG fresh = Percentile(g_tickFreshCost.samples, g_tickFreshCost.count, 9, 10) + Upload() - g_period;
            if (fresh > need)
                need = fresh;
        }
        int wanted = (int)((need + g_period - 1) / g_period);
        if (wanted < floor)
            wanted = floor;
        if (wanted > kMaxDivisor)
            wanted = kMaxDivisor;

        if (wanted >= g_divisor)
        {
            g_divisor = wanted;
            g_fasterSince = 0;
        }
        else if (!g_fasterSince)
            g_fasterSince = now;
        else if (now - g_fasterSince > g_freq)
        {
            g_divisor = wanted;
            g_fasterSince = 0;
        }
    }

    inline LONGLONG NextTarget(LONGLONG now)
    {
        Refresh(now);
        LONGLONG window = g_divisor * g_period;
        LONGLONG next = Target(g_renderedTarget + window - g_period / 2);
        if (next <= now)
            next = Target(next + (now - next) / window * window + window - g_period / 2);
        return next;
    }

    inline LONGLONG CameraTarget(LONGLONG now)
    {
        if (now >= g_renderedTarget)
            g_renderedTarget = NextTarget(now);
        return g_renderedTarget;
    }

    inline LONGLONG DrawFrom(LONGLONG target, LONGLONG cost)
    {
        return target - Upload() - g_period / 2 - cost;
    }

    inline LONGLONG ShownTarget(LONGLONG now, const CostMedian &cost, LONGLONG &drawFrom, bool next)
    {
        LONGLONG target = next ? (g_renderedTarget = NextTarget(now)) : CameraTarget(now);
        drawFrom = 0;
        if (!cost.value)
            return target;
        LONGLONG shown = Target(now + cost.value + Upload() - g_freq / 2000);
        if (shown > target)
        {
            LONGLONG window = g_divisor * g_period;
            target += (shown - target + window - 1) / window * window;
            g_renderedTarget = target;
        }
        drawFrom = DrawFrom(target, cost.value);
        return target;
    }

    inline LONGLONG WaitToDraw(LONGLONG until)
    {
        LONGLONG from = Now(), now = from;
        while (now < until)
        {
            YieldProcessor();
            now = Now();
        }
        return now - from;
    }

    inline LONGLONG MidFrameDue(LONGLONG now, LONGLONG &target)
    {
        if (now < g_renderedTarget)
            return g_renderedTarget;
        if (!g_freshCost.value || !g_reuseCost.value)
            return MAXLONGLONG;
        target = NextTarget(now);
        LONGLONG from = target - Upload() - g_freshCost.value - g_logicTailCost.value;
        if (now < from)
            return from;
        LONGLONG draw = DrawFrom(target, g_reuseCost.value);
        if (now < draw)
            return draw;
        if (now + g_reuseCost.value + Upload() - g_freq / 2000 >= target)
            return target;
        return now;
    }

    inline LONGLONG Shared(LONGLONG &value)
    {
        return InterlockedCompareExchange64(&value, 0, 0);
    }

    inline bool PresentSlot(LONGLONG now)
    {
        LONGLONG period = Shared(g_period);
        if (!period)
            return true;
        int divisor = g_divisor > MinDivisor() ? g_divisor : MinDivisor();
        if (divisor <= 1)
            return true;
        LONGLONG anchor = Shared(g_renderedTarget);
        if (!anchor)
            anchor = Shared(g_anchor);
        LONGLONG slot = now - anchor + period / 2;
        slot = slot >= 0 ? slot / period : -((period - 1 - slot) / period);
        return slot % divisor == 0;
    }

    inline LONGLONG TickAt(LONGLONG deadline)
    {
        return Target(deadline - g_period / 2) - g_period / 2;
    }

    inline LONGLONG RenderDue(LONGLONG now, LONGLONG cost)
    {
        LONGLONG draw = DrawFrom(NextTarget(now), cost);
        return draw > now ? draw : now;
    }
}
